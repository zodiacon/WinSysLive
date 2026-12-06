#include "pch.h"
#include "Alerts.h"
#include "resource.h"
#include "AppSettings.h"
#include "FormatHelper.h"
#include "Recorders.h"
#include "LeakWatcher.h"
#include "WslWatch.h"
#include <WinSys/SecurityHelper.h>
#include <WinSys/SystemInfo.h>
#include <WinSys/ServiceManager.h>
#include <WinSys/Helpers.h>
#include <ranges>

using namespace WinSys;

namespace {
	int64_t Now() {
		FILETIME ft;
		::GetSystemTimeAsFileTime(&ft);
		return (int64_t)ULARGE_INTEGER{ ft.dwLowDateTime, ft.dwHighDateTime }.QuadPart;
	}
}

std::vector<CAlerts::ServiceChange> CAlerts::UpdateServices() {
	std::vector<ServiceChange> changes;
	auto services = ServiceManager::EnumServices(ServiceEnumType::AllServices);
	if (services.empty())
		return changes;	// the enumeration failed: what's known stays
	bool baseline = m_Services.empty();
	std::unordered_map<std::wstring, KnownService> current;
	current.reserve(services.size());
	for (auto& svc : services) {
		auto& status = svc.GetStatusProcess();
		auto state = status.CurrentState;
		auto it = m_Services.find(svc.GetName());
		KnownService known = it != m_Services.end() ? it->second : KnownService{ state, status.ProcessId };
		// pending states are waited out: a change when a service gets to running or stopped
		if (!baseline && it != m_Services.end() && state != known.State
			&& (state == WinSys::ServiceState::Running || state == WinSys::ServiceState::Stopped)) {
			changes.push_back({ svc.GetName(), svc.GetDisplayName(), state, state == WinSys::ServiceState::Running ? status.ProcessId : known.Pid,
				status.Win32ExitCode, status.ServiceSpecificExitCode });
		}
		if (state == WinSys::ServiceState::Running || state == WinSys::ServiceState::Stopped || state == WinSys::ServiceState::Paused)
			known.State = state;
		if (status.ProcessId)
			known.Pid = status.ProcessId;
		current[svc.GetName()] = known;
	}
	m_Services = std::move(current);
	return changes;
}

std::vector<AlertRule> CAlerts::Load() {
	return AlertRule::ParseRules(std::wstring(AppSettings::Get().AlertRules()));
}

void CAlerts::Save(std::vector<AlertRule> const& rules) {
	auto& settings = AppSettings::Get();
	settings.AlertRules(AlertRule::FormatRules(rules));
	settings.Save();
}

CAlerts::~CAlerts() {
	m_EventWatcher.Stop();
}

void CAlerts::OnEvent(EventLogEntry&& entry) {
	std::lock_guard lock(m_EventLock);
	if (m_Events.size() < MaxQueued)
		m_Events.push_back(std::move(entry));
}

void CAlerts::UpdateEventWatcher() {
	m_EventWatcher.Stop();
	{
		std::lock_guard lock(m_EventLock);
		m_Events.clear();
	}
	std::vector<std::pair<std::wstring, std::wstring>> queries;
	for (auto& log : AlertRule::EventLogs())
		if (auto query = AlertRule::EventQuery(m_Rules, log); !query.empty())
			queries.push_back({ log, query });
	// a log that can't be watched (Security without elevation) leaves the others
	if (!queries.empty())
		// with the events' data fields, for the alerts' text (EventAlertText): read with the event, not found again later
		m_EventWatcher.Start(queries, *this, true);
}

void CAlerts::SetRules(std::vector<AlertRule> rules) {
	m_Rules = std::move(rules);
	UpdateEventWatcher();
	// the conditions start over (a rule edited is a new rule)
	m_States.assign(m_Rules.size(), {});
}

std::wstring CAlerts::CountKey(AlertRule rule) {
	rule.Enabled = true;
	return AlertRule::FormatRules({ rule });
}

AlertCount CAlerts::GetCount(AlertRule const& rule) const {
	auto it = m_Counts.find(CountKey(rule));
	return it == m_Counts.end() ? AlertCount{} : it->second;
}

std::vector<AlertRule> const& CAlerts::GetRules() const {
	return m_Rules;
}

bool CAlerts::AnyEnabled() const {
	return std::ranges::any_of(m_Rules, &AlertRule::Enabled);
}

std::deque<AlertEvent> const& CAlerts::GetRecent() const {
	return m_Recent;
}

void CAlerts::ClearRecent() {
	m_Recent.clear();
}

void CAlerts::UpdateTampering(WinSys::ProcessManager<ProcessInfoEx>& pm) {
	for (auto& p : pm.GetTerminatedProcesses()) {
		m_Integrity.Forget(p->Key);
		for (auto& state : m_States) {
			state.ImageReported.erase(p->Key);
			state.ParentReported.erase(p->Key);
		}
	}
	if (std::ranges::none_of(m_Rules, [](auto& r) { return r.Enabled && r.Kind == AlertKind::ProcessTampered; })) {
		m_Creations.reset();
		m_CreationsTried = false;
		return;
	}
	// the kernel provider's session needs administrator rights; tried once while the rule stays on
	if (!m_Creations && !m_CreationsTried) {
		m_CreationsTried = true;
		if (WinSys::SecurityHelper::IsRunningElevated())
			m_Creations = Recorders::AcquireProcessCreation();
	}
	FILETIME ft;
	::GetSystemTimeAsFileTime(&ft);
	auto now = (int64_t)ULARGE_INTEGER{ ft.dwLowDateTime, ft.dwHighDateTime }.QuadPart;
	// as the Processes view does: not Idle and System, and a new process once it's two seconds old
	for (auto& p : pm.GetProcesses())
		if (p->Id > 4 && now - p->Key.Created >= 2 * 10000000LL)
			m_Integrity.CheckImage(p->Key);
}

void CAlerts::EvaluateLinux(size_t index, std::function<void(std::wstring, uint32_t, bool, std::wstring const&)> const& add, bool baseline, uint64_t tick) {
	auto& rule = m_Rules[index];
	auto& state = m_States[index];
	auto& distros = m_Wsl->GetDistros();
	// the distributions that stopped take their conditions with them
	std::erase_if(state.Linux, [&](auto& pair) { return !distros.contains(pair.first); });
	auto limit = AlertRule::FormatNumber(rule.Threshold) + (rule.Kind == AlertKind::LinuxProcessCpu ? L"%" : L" MB");
	for (auto& [name, d] : distros) {
		if (!d.Fresh)
			continue;
		auto& processes = d.Last.Processes;
		switch (rule.Kind) {
			case AlertKind::LinuxProcessStarted:
				if (!baseline)
					for (auto i : d.Changes.GetStarted())
						if (AlertRule::MatchesLinux(rule.Pattern, name, processes[i].Name))
							add(std::format(L"{} ({}) started in {}", processes[i].Name, processes[i].Pid, name), processes[i].Pid, true, name);
				break;

			case AlertKind::LinuxProcessExited:
				if (!baseline)
					for (auto& e : d.Changes.GetExited())
						if (AlertRule::MatchesLinux(rule.Pattern, name, e.Name))
							add(std::format(L"{} ({}) exited in {}", e.Name, e.Pid, name), e.Pid, false, name);
				break;

			case AlertKind::LinuxProcessCpu:
			case AlertKind::LinuxProcessMemory:
			{
				bool isCpu = rule.Kind == AlertKind::LinuxProcessCpu;
				auto& known = state.Linux[name];
				std::map<std::pair<uint32_t, uint64_t>, AlertCondition> current;
				for (size_t i = 0; i < processes.size(); i++) {
					auto& p = processes[i];
					if (!AlertRule::MatchesLinux(rule.Pattern, name, p.Name))
						continue;
					std::pair key{ p.Pid, p.StartTicks };
					auto it = known.find(key);
					auto condition = it == known.end() ? AlertCondition{} : it->second;
					// a process's CPU needs a frame before
					auto cpu = d.Changes.GetCpu(i);
					if (isCpu && !cpu) {
						if (condition.Since)
							current[key] = condition;
						continue;
					}
					double value = isCpu ? *cpu : p.ResidentBytes / 1048576.0;
					if (condition.Update(value > rule.Threshold, tick, rule.Seconds) && !baseline) {
						auto now = isCpu ? std::format(L"{:.0f}%", value) : FormatHelper::FormatBytes((int64_t)p.ResidentBytes);
						add(std::format(L"{} ({}) in {}: {} above {}{} (now {})", p.Name, p.Pid, name, isCpu ? L"CPU" : L"memory",
							limit, AlertRule::ForSeconds(rule.Seconds), now), p.Pid, true, name);
					}
					if (condition.Since)
						current[key] = condition;
				}
				known = std::move(current);
				break;
			}
		}
	}
}

std::vector<AlertEvent> CAlerts::Evaluate(WinSys::ProcessManager<ProcessInfoEx>& pm, std::optional<double> cpu, LeakWatcher const* leaks) {
	std::vector<AlertEvent> events;
	bool baseline = !m_Baseline;
	m_Baseline = true;
	// the WSL watcher while a Linux rule is on: its frames from the next refresh (Recorders::OnRefresh updates it)
	if (std::ranges::any_of(m_Rules, [](auto& r) { return r.Enabled && AlertRule::IsLinuxKind(r.Kind); })) {
		if (!m_Wsl)
			m_Wsl = WslWatch::Acquire();
	}
	else
		m_Wsl.reset();
	if (!AnyEnabled())
		return events;

	auto time = Now();
	auto tick = ::GetTickCount64();
	// each rule's alerts of this update, throttled at the end (AlertThrottle: grouped, held back in its quiet period)
	std::vector<std::vector<AlertEvent>> pending(m_Rules.size());
	auto add = [&](size_t rule, std::wstring text, uint32_t pid = 0, bool running = false) {
		pending[rule].push_back({ time, std::move(text), pid, running });
	};

	// the system's values, read only if a rule needs them
	std::optional<double> commit, memory;
	bool needPerf = std::ranges::any_of(m_Rules, [](auto& r) {
		return r.Enabled && (r.Kind == AlertKind::CommitCharge || r.Kind == AlertKind::PhysicalMemory);
		});
	if (needPerf) {
		if (m_PageSize == 0)
			if (auto basic = SystemInfo::GetBasicInformation()) {
				m_PageSize = basic->PageSize;
				m_PhysicalTotal = (int64_t)basic->NumberOfPhysicalPages * basic->PageSize;
			}
		if (auto perf = SystemInfo::GetPerformanceInformation(); perf && m_PageSize) {
			if (perf->CommitLimit)
				commit = 100.0 * perf->CommittedPages / perf->CommitLimit;
			if (m_PhysicalTotal)
				memory = 100.0 * (m_PhysicalTotal - (int64_t)perf->AvailablePages * m_PageSize) / m_PhysicalTotal;
		}
	}

	// the services' changes, enumerated only while a service rule is on (off: the next read is a baseline again)
	std::vector<ServiceChange> serviceChanges;
	if (std::ranges::any_of(m_Rules, [](auto& r) { return r.Enabled && AlertRule::IsServiceKind(r.Kind); }))
		serviceChanges = UpdateServices();
	else
		m_Services.clear();

	// the events the watcher queued since the last update; an event fires its first matching rule only
	std::vector<EventLogEntry> logged;
	{
		std::lock_guard lock(m_EventLock);
		logged.swap(m_Events);
	}
	for (auto& e : logged) {
		auto rule = std::ranges::find_if(m_Rules, [&](auto& r) {
			return r.Enabled && r.MatchesEvent(e.Channel, e.Provider, e.EventId, e.IsAuditFailure());
			});
		if (rule == m_Rules.end())
			continue;
		auto line = e.Message.substr(0, e.Message.find_first_of(L"\r\n"));
		line = EventAlertText::Summarize(e.Channel, e.EventId, line, e.Data);
		auto p = e.ProcessId ? pm.GetProcessById(e.ProcessId) : nullptr;
		bool running = p && p->Key.Created <= e.Time;
		// the Security log's own source goes without saying (the summary is what matters, and a balloon is short)
		bool auditing = e.Provider == L"Microsoft-Windows-Security-Auditing";
		add(rule - m_Rules.begin(), rule->Kind == AlertKind::AuditFailure
			? std::format(L"Security audit failure {}{}: {}", e.EventId, auditing ? L"" : L" (" + e.Provider + L")", line)
			: std::format(L"{} event {}{}: {}", e.Channel, e.EventId, auditing ? L"" : L" from " + e.Provider, line), e.ProcessId, running);
	}

	UpdateTampering(pm);
	auto processes = pm.GetProcesses();
	for (size_t i = 0; i < m_Rules.size(); i++) {
		auto& rule = m_Rules[i];
		auto& state = m_States[i];
		if (!rule.Enabled)
			continue;
		auto limit = AlertRule::FormatNumber(rule.Threshold) + (rule.Kind == AlertKind::ProcessPrivateBytes ? L" MB" : L"%");
		switch (rule.Kind) {
			case AlertKind::ProcessStarted:
				if (!baseline)
					for (auto& p : pm.GetNewProcesses())
						if (AlertRule::Matches(rule.Pattern, p->GetImageName()))
							add(i, std::format(L"{} ({}) started", p->GetImageName(), p->Id), p->Id, true);
				break;

			case AlertKind::ProcessExited:
				if (!baseline)
					for (auto& p : pm.GetTerminatedProcesses())
						if (AlertRule::Matches(rule.Pattern, p->GetImageName()))
							add(i, std::format(L"{} ({}) exited", p->GetImageName(), p->Id), p->Id, false);
				break;

			case AlertKind::SystemCpu:
			case AlertKind::CommitCharge:
			case AlertKind::PhysicalMemory:
			{
				auto value = rule.Kind == AlertKind::SystemCpu ? cpu : rule.Kind == AlertKind::CommitCharge ? commit : memory;
				if (!value)
					break;
				if (state.System.Update(*value > rule.Threshold, tick, rule.Seconds) && !baseline) {
					PCWSTR what = rule.Kind == AlertKind::SystemCpu ? L"CPU" : rule.Kind == AlertKind::CommitCharge ? L"Commit charge" : L"Physical memory";
					add(i, std::format(L"{} above {}{} (now {:.0f}%)", what, limit, AlertRule::ForSeconds(rule.Seconds), *value));
				}
				break;
			}

			case AlertKind::ProcessCpu:
			case AlertKind::ProcessPrivateBytes:
			{
				std::unordered_map<ProcessOrThreadKey, AlertCondition> current;
				for (auto& p : processes) {
					// Idle's CPU is the idle time
					if (p->Id == 0 || !AlertRule::Matches(rule.Pattern, p->GetImageName()))
						continue;
					double value = rule.Kind == AlertKind::ProcessCpu ? p->CPU / 10000.0 : p->NativeInfo->PrivatePageCount / 1048576.0;
					auto condition = state.Processes.contains(p->Key) ? state.Processes[p->Key] : AlertCondition{};
					if (condition.Update(value > rule.Threshold, tick, rule.Seconds) && !baseline) {
						auto now = rule.Kind == AlertKind::ProcessCpu ? std::format(L"{:.0f}%", value)
							: FormatHelper::FormatBytes((int64_t)p->NativeInfo->PrivatePageCount);
						add(i, std::format(L"{} ({}): {} above {}{} (now {})", p->GetImageName(), p->Id,
							rule.Kind == AlertKind::ProcessCpu ? L"CPU" : L"private bytes", limit, AlertRule::ForSeconds(rule.Seconds), now), p->Id, true);
					}
					// only the processes still running are kept
					if (condition.Since)
						current[p->Key] = condition;
				}
				state.Processes = std::move(current);
				break;
			}

			case AlertKind::ProcessTampered:
				// the processes already tampered with when the rule comes on too: each once
				for (auto& p : processes) {
					if (!AlertRule::Matches(rule.Pattern, p->GetImageName()))
						continue;
					if (auto image = m_Integrity.GetImage(p->Key); image && IntegrityChecker::IsTampered(*image) && state.ImageReported.insert(p->Key).second)
						add(i, std::format(L"{} ({}): {}: {}", p->GetImageName(), p->Id, WinSys::ProcessIntegrity::StatusText(image->Status), image->Detail), p->Id, true);
					if (m_Creations)
						if (auto c = m_Creations->Get(p->Key); c && c->Creator == WinSys::ProcessCreator::Other && state.ParentReported.insert(p->Key).second)
							add(i, std::format(L"{} ({}): {}", p->GetImageName(), p->Id, WinSys::ProcessCreationParser::Describe(*c)), p->Id, true);
				}
				break;

			case AlertKind::ProcessLeaks: {
				// each counter of each process once while it runs (a leak goes on: one alert says it); nothing while
				// Leak Watch is off
				std::unordered_map<WinSys::ProcessOrThreadKey, unsigned> reported;
				for (auto& p : processes) {
					if (!leaks || !AlertRule::Matches(rule.Pattern, p->GetImageName()))
						continue;
					auto it = state.LeakReported.find(p->Key);
					unsigned bits = it == state.LeakReported.end() ? 0 : it->second;
					for (auto& f : leaks->GetFindings(p->Key)) {
						auto bit = 1u << (int)f.Counter;
						if (bits & bit)
							continue;
						bits |= bit;
						add(i, std::format(L"{} ({}) may be leaking: {}", p->GetImageName(), p->Id, LeakDetector::Describe(f)), p->Id, true);
					}
					if (bits)
						reported[p->Key] = bits;
				}
				state.LeakReported = std::move(reported);
				break;
			}

			case AlertKind::LinuxProcessStarted:
			case AlertKind::LinuxProcessExited:
			case AlertKind::LinuxProcessCpu:
			case AlertKind::LinuxProcessMemory:
				if (m_Wsl)
					EvaluateLinux(i, [&](std::wstring text, uint32_t pid, bool running, std::wstring const& distro) {
						pending[i].push_back({ time, std::move(text), pid, running, distro });
						}, baseline, tick);
				break;

			case AlertKind::ServiceStarted:
			case AlertKind::ServiceStopped:
			case AlertKind::ServiceFailed:
				for (auto& c : serviceChanges) {
					if (!AlertRule::Matches(rule.Pattern, c.Name) && !AlertRule::Matches(rule.Pattern, c.DisplayName))
						continue;
					bool failed = c.State == WinSys::ServiceState::Stopped && c.ExitCode != 0 && c.ExitCode != ERROR_SERVICE_NEVER_STARTED;
					auto label = std::format(L"{} ({})", c.DisplayName, c.Name);
					if (rule.Kind == AlertKind::ServiceStarted && c.State == WinSys::ServiceState::Running)
						add(i, std::format(L"Service {} started (PID {})", label, c.Pid), c.Pid, true);
					else if (rule.Kind == AlertKind::ServiceStopped && c.State == WinSys::ServiceState::Stopped)
						add(i, std::format(L"Service {} stopped{}", label, failed ? L" with an error" : L""), c.Pid, false);
					else if (rule.Kind == AlertKind::ServiceFailed && failed)
						add(i, std::format(L"Service {} failed: {}", label, c.ExitCode == ERROR_SERVICE_SPECIFIC_ERROR
							? std::format(L"service error {} (0x{:X})", c.ServiceExitCode, c.ServiceExitCode)
							: Helpers::GetErrorText(c.ExitCode)), c.Pid, false);
				}
				break;
		}
	}

	for (size_t i = 0; i < pending.size(); i++) {
		if (pending[i].empty())
			continue;
		std::vector<std::wstring> texts;
		for (auto& e : pending[i])
			texts.push_back(e.Text);
		auto shown = m_States[i].Throttle.Apply(texts, tick, m_Rules[i].Quiet);
		auto& count = m_Counts[CountKey(m_Rules[i])];
		count.Fired += texts.size();
		count.Shown += shown.size();
		for (auto& [index, text] : shown) {
			auto e = pending[i][index];
			e.Text = std::move(text);
			events.push_back(std::move(e));
		}
	}

	for (auto& e : events)
		m_Recent.push_back(e);
	while (m_Recent.size() > RecentLimit)
		m_Recent.pop_front();
	return events;
}

CAlertIcon::~CAlertIcon() {
	Remove();
}

void CAlertIcon::Init(HWND hWnd, UINT callbackMessage) {
	m_hWnd = hWnd;
	m_Message = callbackMessage;
}

void CAlertIcon::Show(bool show) {
	m_Wanted = show;
	if (show && !m_Shown)
		Add();
	else if (!show)
		Remove();
}

void CAlertIcon::AddAgain() {
	m_Shown = false;
	if (m_Wanted)
		Add();
}

bool CAlertIcon::Add() {
	NOTIFYICONDATA nid{ sizeof(nid) };
	nid.hWnd = m_hWnd;
	nid.uID = Id;
	nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
	nid.uCallbackMessage = m_Message;
	nid.hIcon = AtlLoadIconImage(IDR_MAINFRAME, LR_SHARED, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON));
	wcscpy_s(nid.szTip, L"WinSysLive alerts");
	m_Shown = ::Shell_NotifyIcon(NIM_ADD, &nid);
	return m_Shown;
}

void CAlertIcon::Remove() {
	if (!m_Shown)
		return;
	NOTIFYICONDATA nid{ sizeof(nid) };
	nid.hWnd = m_hWnd;
	nid.uID = Id;
	::Shell_NotifyIcon(NIM_DELETE, &nid);
	m_Shown = false;
}

void CAlertIcon::Notify(std::wstring const& title, std::wstring const& text) {
	if (!m_Shown && !Add())
		return;
	NOTIFYICONDATA nid{ sizeof(nid) };
	nid.hWnd = m_hWnd;
	nid.uID = Id;
	nid.uFlags = NIF_INFO;
	nid.dwInfoFlags = NIIF_WARNING;
	wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
	wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
	::Shell_NotifyIcon(NIM_MODIFY, &nid);
}
