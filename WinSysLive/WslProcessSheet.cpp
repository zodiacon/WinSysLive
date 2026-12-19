#include "pch.h"
#include "WslProcessSheet.h"
#include "SheetThread.h"
#include "FormatHelper.h"
#include <WTLHelper.h>
#include <ClipboardHelper.h>
#include <DpiHelper.h>

using namespace WinSys;

namespace {
	// polls the helper for a frame; a frame is asked for every UpdateInterval
	const UINT_PTR PollTimerId = 1;
	const UINT PollInterval = 100;

	std::wstring TicksText(uint64_t ticks, uint32_t clockTicks) {
		return FormatHelper::FormatTimeSpan(int64_t(ticks * 10'000'000 / (std::max)(1u, clockTicks)));
	}
}

//
// CWslGeneralPage
//

CWslGeneralPage::CWslGeneralPage(WslProcessProperties const& props) : m_Props(props), m_Process(props.Process), m_ParentName(props.ParentName) {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"General";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_PROCESS);
}

LRESULT CWslGeneralPage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	auto font = GetFont();
	m_List.Create(m_hWnd, IdList);
	m_Status.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, IdStatus);
	m_Status.SetFont(font);
	m_Terminate.Create(m_hWnd, rcDefault, L"&Terminate", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdTerminate);
	m_Terminate.SetFont(font);
	m_Kill.Create(m_hWnd, rcDefault, L"&Kill", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdKill);
	m_Kill.SetFont(font);
	m_Copy.Create(m_hWnd, rcDefault, L"&Copy All", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdCopy);
	m_Copy.SetFont(font);
	m_Status.SetWindowText(L"Reading the process...");
	Fill();
	// the page's WM_SIZE came before its controls were made, and another comes only if the sheet's size changes
	CRect rc;
	GetClientRect(&rc);
	BOOL handled;
	OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
	return TRUE;
}

LRESULT CWslGeneralPage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	if (!m_List)
		return 0;
	int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
	// the other pages' margins and buttons, in dialog units
	CRect units(7, 52, 14, 6);
	MapDialogRect(&units);
	int margin = units.left, bw = units.top, bh = units.right, gap = units.bottom;
	int y = cy - margin - bh;
	m_List.MoveWindow(margin, margin, (std::max)(0, cx - 2 * margin), (std::max)(0, y - gap - margin));
	m_List.FitValueColumn();
	int x = cx - margin - bw;
	m_Copy.MoveWindow(x, y, bw, bh);
	x -= bw + gap;
	m_Kill.MoveWindow(x, y, bw, bh);
	x -= bw + gap;
	m_Terminate.MoveWindow(x, y, bw, bh);
	m_Status.MoveWindow(margin, y, (std::max)(0, x - gap - margin), bh);
	return 0;
}

void CWslGeneralPage::Update(WslProcess const& process, std::wstring const& parentName, float cpu) {
	m_Process = process;
	m_ParentName = parentName;
	m_Cpu = cpu;
	if (!m_List)
		return;
	m_Status.SetWindowText(L"");
	Fill();
}

void CWslGeneralPage::UpdateNamespaces(WslDetails const& details) {
	m_Namespaces = details.Namespaces;
	m_Cgroups = details.Cgroups;
	if (m_List)
		Fill();
}

void CWslGeneralPage::SetExited() {
	m_Exited = true;
	if (!m_List)
		return;
	m_Status.SetWindowText(L"The process has exited: its last values");
	m_Terminate.EnableWindow(FALSE);
	m_Kill.EnableWindow(FALSE);
	Fill();
}

void CWslGeneralPage::Fill() {
	auto& p = m_Process;
	auto clock = m_Props.ClockTicks;
	std::vector<SectionRow> rows;
	auto header = [&](PCWSTR name) { rows.push_back({ name, L"", true }); };
	auto add = [&](PCWSTR name, std::wstring value) { rows.push_back({ name, std::move(value) }); };

	header(L"Process");
	add(L"Name", p.Name);
	add(L"PID", std::to_wstring(p.Pid));
	add(L"Parent", p.ParentPid == 0 ? L"" : m_ParentName.empty() ? std::format(L"{} (not running)", p.ParentPid)
		: std::format(L"{} ({})", m_ParentName, p.ParentPid));
	add(L"User", p.Uid == UINT32_MAX ? p.User : std::format(L"{} ({})", p.User, p.Uid));
	add(L"Distribution", m_Props.Distro);
	add(L"State", m_Exited ? L"Exited" : WslProtocol::StateName(p.State));
	add(L"Command line", p.CommandLine);
	add(L"Executable", p.IsWslInit() ? p.Executable + L" (WSL's own)" : p.Executable);
	add(L"Current directory", p.WorkingDirectory);
	add(L"Start time", m_Props.StartTime ? FormatHelper::FormatDateTime(m_Props.StartTime) : L"");
	add(L"Process group", std::to_wstring(p.ProcessGroup));
	add(L"Session", std::to_wstring(p.Session));
	add(L"Terminal", WslProtocol::TerminalName(p.Terminal));
	add(L"Control group", p.Cgroup);
	// v1's hierarchies, each with a group of its own
	for (auto& group : m_Cgroups)
		if (!group.Controllers.empty())
			rows.push_back({ std::format(L"Control group ({})", group.Controllers), group.Path });

	header(L"Scheduling");
	add(L"Priority", std::to_wstring(p.Priority));
	add(L"Nice", std::to_wstring(p.Nice));
	add(L"Policy", WslProtocol::PolicyName(p.Policy));
	add(L"Last processor", std::to_wstring(p.Processor));
	add(L"Threads", std::to_wstring(p.Threads));

	header(L"CPU");
	add(L"CPU (%)", m_Cpu >= 0 && !m_Exited ? std::format(L"{:.2f}", m_Cpu) : L"");
	add(L"CPU time", TicksText(p.UserTicks + p.SystemTicks, clock));
	add(L"User time", TicksText(p.UserTicks, clock));
	add(L"System time", TicksText(p.SystemTicks, clock));

	header(L"Memory");
	add(L"Resident", FormatHelper::FormatSize(p.ResidentBytes));
	add(L"Virtual size", FormatHelper::FormatSize(p.VirtualBytes));
	if (p.HasMemory) {
		add(L"Private (anonymous)", FormatHelper::FormatSize(p.RssAnon));
		add(L"File-backed", FormatHelper::FormatSize(p.RssFile));
		add(L"Shared memory", FormatHelper::FormatSize(p.RssShmem));
		add(L"Swapped out", FormatHelper::FormatSize(p.Swap));
	}
	// smaps_rollup's, asked for while this page is shown
	if (p.HasRollup) {
		add(L"Proportional (PSS)", FormatHelper::FormatSize(p.Pss));
		add(L"Unique (USS)", FormatHelper::FormatSize(p.Uss));
		add(L"Dirty", FormatHelper::FormatSize(p.Dirty));
		add(L"Swapped out (PSS)", FormatHelper::FormatSize(p.SwapPss));
	}

	// asked for while this page is shown; the PID namespace is the tree's until then
	header(L"Namespaces");
	for (auto& ns : m_Namespaces)
		rows.push_back({ WslProtocol::NamespaceName(ns.Type), WslProtocol::NamespaceText(ns) });
	if (m_Namespaces.empty())
		add(L"PID", p.PidNamespace ? std::to_wstring(p.PidNamespace) : L"");

	m_List.SetRows(std::move(rows));
}

LRESULT CWslGeneralPage::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	ClipboardHelper::CopyText(m_hWnd, m_List.Text().c_str());
	return 0;
}

LRESULT CWslGeneralPage::OnSignal(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& p = m_Process;
	bool kill = wID == IdKill;
	auto verb = kill ? L"Kill" : L"Terminate";
	auto text = std::format(L"{} {} (PID {}) in {}?{}", verb, p.Name, p.Pid, m_Props.Distro,
		p.Pid == 1 ? L"\n\nIt's the distribution's init: the distribution stops." : L"");
	if (AtlMessageBox(m_hWnd, text.c_str(), IDR_MAINFRAME, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
		return 0;
	CWaitCursor wait;
	std::wstring error;
	if (!WslDistros::Signal(m_Props.Distro, p.Pid, kill ? L"KILL" : L"TERM", error))
		AtlMessageBox(m_hWnd, std::format(L"{} {} (PID {}) failed: {}", verb, p.Name, p.Pid, error).c_str(), IDR_MAINFRAME, MB_ICONERROR);
	return 0;
}

//
// CWslProcessSheet
//

CWslProcessSheet::CWslProcessSheet(WslProcessProperties props) : m_Props(std::move(props)) {
	auto& p = m_Props.Process;
	m_Title = std::format(L"{} ({}) in {} Properties", p.Name, p.Pid, m_Props.Distro);
	SetTitle(m_Title.c_str());
	m_psh.dwFlags |= PSH_NOCONTEXTHELP | PSH_NOAPPLYNOW;

	auto module = _Module.GetResourceInstance();
	::LoadIconWithScaleDown(module, MAKEINTRESOURCE(IDI_WSL), ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON), &m_Icon.m_hIcon);
	::LoadIconWithScaleDown(module, MAKEINTRESOURCE(IDI_WSL), ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), &m_SmallIcon.m_hIcon);

	// a page shown asks for its details at once, not at the next interval
	auto activated = [this] {
		if (m_hWnd)
			Request();
		};
	// the pages' order is the tabs', the Windows sheet's
	m_General = std::make_unique<CWslGeneralPage>(m_Props);
	AddPage(*m_General);
	m_Performance = std::make_unique<CWslProcessPerformancePage>(m_Props.UpdateInterval);
	AddPage(*m_Performance);
	m_Status = std::make_unique<CWslStatusPage>();
	AddPage(*m_Status);
	m_Limits = std::make_unique<CWslSheetListPage<CWslLimitsPage>>(L"Limits", IDI_JOB, m_Props.LimitsColumns, activated);
	AddPage(*m_Limits);
	m_Environment = std::make_unique<CWslSheetListPage<CWslEnvironmentPage>>(L"Environment", IDI_ENVIRONMENT, m_Props.EnvironmentColumns, activated);
	AddPage(*m_Environment);
	m_Memory = std::make_unique<CWslSheetListPage<CWslMemoryPage>>(L"Memory", IDI_MEMORY, m_Props.MemoryColumns, activated);
	AddPage(*m_Memory);
	m_Threads = std::make_unique<CWslSheetListPage<CWslThreadsPage>>(L"Threads", IDI_THREADS, m_Props.ThreadColumns, activated);
	AddPage(*m_Threads);
	m_Modules = std::make_unique<CWslSheetListPage<CWslModulesPage>>(L"Modules", IDI_MODULES, m_Props.ModuleColumns, activated);
	AddPage(*m_Modules);
	m_Files = std::make_unique<CWslSheetListPage<CWslFilesPage>>(L"File Descriptors", IDI_HANDLES, m_Props.FileColumns, activated);
	AddPage(*m_Files);
	m_Network = std::make_unique<CWslSheetListPage<CWslNetworkPage>>(L"Network", IDI_NETWORK, m_Props.NetworkColumns, activated);
	AddPage(*m_Network);
}

void CWslProcessSheet::OnSheetInitialized() {
	BaseSheet::OnSheetInitialized();
	// a window of its own: the main window belongs to another thread
	ModifyStyleEx(0, WS_EX_APPWINDOW);
	SetIcon(m_Icon, TRUE);
	SetIcon(m_SmallIcon, FALSE);

	// only a Close button: nothing to apply or cancel
	CWindow cancel(GetDlgItem(IDCANCEL));
	// hidden, not disabled: Escape and the close box still close the sheet
	cancel.ShowWindow(SW_HIDE);
	GetDlgItem(IDOK).SetWindowText(L"Close");
	PostMessage(WM_NEXTDLGCTL, (WPARAM)GetDlgItem(IDOK).m_hWnd, TRUE);

	// the controls are themed by WTLHelper's hook (InitThread), the title bar is not
	DarkMode::setDarkTitleBarEx(m_hWnd, true);

	// as root, as the WSL tab's: another user's process's details too
	if (!m_Monitor.Start(m_Props.Distro, true)) {
		SetExited();
		return;
	}
	Request();
	SetTimer(PollTimerId, PollInterval, nullptr);
}

LRESULT CWslProcessSheet::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	KillTimer(PollTimerId);
	m_Monitor.Stop();
	bHandled = FALSE;
	return 0;
}

LRESULT CWslProcessSheet::OnTimer(UINT /*uMsg*/, WPARAM id, LPARAM /*lParam*/, BOOL& bHandled) {
	if (id != PollTimerId) {
		bHandled = FALSE;
		return 0;
	}
	Poll();
	return 0;
}

void CWslProcessSheet::Poll() {
	if (m_Exited)
		return;
	if (auto frame = m_Monitor.TakeFrame()) {
		m_Pending = false;
		Apply(*frame);
		if (m_Exited)
			return;
	}
	// wsl.exe ended: the distribution stopped
	if (!m_Monitor.IsRunning()) {
		SetExited();
		return;
	}
	if (!m_Pending && ::GetTickCount64() - m_LastRequest >= (ULONGLONG)m_Props.UpdateInterval)
		Request();
}

WslDetailKind CWslProcessSheet::GetWantedKinds() const {
	// the threads always: a few lines, and the main thread's start tells a reused PID
	auto kinds = WslDetailKind::Threads;
	auto active = GetActivePage();
	if (m_Files->m_hWnd && active == m_Files->m_hWnd)
		kinds |= WslDetailKind::Files;
	else if (m_Modules->m_hWnd && active == m_Modules->m_hWnd)
		kinds |= WslDetailKind::Maps;
	else if (m_Environment->m_hWnd && active == m_Environment->m_hWnd)
		kinds |= WslDetailKind::Environment;
	else if (m_Memory->m_hWnd && active == m_Memory->m_hWnd)
		kinds |= WslDetailKind::Memory;
	else if (m_Network->m_hWnd && active == m_Network->m_hWnd)
		kinds |= WslDetailKind::Network;
	else if ((m_Status->m_hWnd && active == m_Status->m_hWnd) || (m_Limits->m_hWnd && active == m_Limits->m_hWnd))
		kinds |= WslDetailKind::Status;
	else if (m_General->m_hWnd && active == m_General->m_hWnd)
		kinds |= WslDetailKind::Namespaces;
	return kinds;
}

void CWslProcessSheet::Request() {
	if (m_Exited)
		return;
	// the processes' smaps_rollup for the General page's memory (the helper reads them all: only while it's shown)
	auto active = GetActivePage();
	bool general = active && active == m_General->m_hWnd;
	m_Monitor.Request(false, m_Props.Process.Pid, GetWantedKinds(), general);
	m_Pending = true;
	m_LastRequest = ::GetTickCount64();
}

void CWslProcessSheet::Apply(WslFrame const& frame) {
	auto& target = m_Props.Process;
	auto it = std::ranges::find_if(frame.Processes, [&](auto& p) { return p.Pid == target.Pid && p.StartTicks == target.StartTicks; });
	if (it == frame.Processes.end()) {
		SetExited();
		return;
	}
	auto clock = m_Monitor.GetSystem() ? m_Monitor.GetSystem()->ClockTicks : m_Props.ClockTicks;
	m_Props.ClockTicks = clock;
	// its share of all of the VM's processors since the previous frame, as the tree's
	auto ticks = it->UserTicks + it->SystemTicks;
	float cpu = -1, kernel = -1;
	if (m_PrevTotalTicks && frame.CpuTotalTicks > m_PrevTotalTicks) {
		auto total = float(frame.CpuTotalTicks - m_PrevTotalTicks);
		cpu = 100.0f * float(ticks >= m_PrevTicks ? ticks - m_PrevTicks : 0) / total;
		kernel = 100.0f * float(it->SystemTicks >= m_PrevSystemTicks ? it->SystemTicks - m_PrevSystemTicks : 0) / total;
	}
	m_PrevTotalTicks = frame.CpuTotalTicks;
	m_PrevTicks = ticks;
	m_PrevSystemTicks = it->SystemTicks;
	// a sample a frame from the second (the first has no CPU yet)
	if (cpu >= 0)
		m_Performance->Push({ cpu, kernel, it->ResidentBytes, it->RssAnon, it->VirtualBytes, it->Threads });
	auto parent = std::ranges::find(frame.Processes, it->ParentPid, &WslProcess::Pid);
	// a frame asked for while another page was shown has no smaps_rollup: the last values stay
	auto process = *it;
	if (process.HasRollup)
		m_Rollup = process;
	else if (m_Rollup.HasRollup) {
		process.HasRollup = true;
		process.Pss = m_Rollup.Pss;
		process.Uss = m_Rollup.Uss;
		process.Dirty = m_Rollup.Dirty;
		process.SwapPss = m_Rollup.SwapPss;
	}
	m_General->Update(process, parent != frame.Processes.end() ? parent->Name : std::wstring(), cpu);

	if (!frame.Details || frame.Details->Pid != target.Pid)
		return;
	auto& details = *frame.Details;
	// the PID taken by another process since, or gone while the details were read: the process is gone
	auto main = std::ranges::find(details.Threads, details.Pid, &WslThread::Tid);
	auto has = [&](WslDetailKind kind) { return (details.Kinds & kind) != WslDetailKind::None; };
	if ((main != details.Threads.end() && main->StartTicks != target.StartTicks)
		|| (has(WslDetailKind::Threads) && details.ThreadsAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Files) && details.FilesAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Maps) && details.MapsAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Environment) && details.EnvironmentAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Memory) && details.MemoryAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Network) && details.NetworkAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Status) && details.StatusAccess == WslAccess::Gone)
		|| (has(WslDetailKind::Namespaces) && details.NamespacesAccess == WslAccess::Gone)) {
		SetExited();
		return;
	}
	if (has(WslDetailKind::Namespaces))
		m_General->UpdateNamespaces(details);
	if (has(WslDetailKind::Threads))
		if (auto page = m_Threads->GetPage())
			page->Update(details, frame.CpuTotalTicks, clock, frame.UptimeSeconds, frame.ReadTime);
	if (has(WslDetailKind::Files))
		if (auto page = m_Files->GetPage())
			page->Update(details);
	if (has(WslDetailKind::Maps))
		if (auto page = m_Modules->GetPage())
			page->Update(details);
	if (has(WslDetailKind::Environment))
		if (auto page = m_Environment->GetPage())
			page->Update(details);
	if (has(WslDetailKind::Memory))
		if (auto page = m_Memory->GetPage())
			page->Update(details);
	if (has(WslDetailKind::Network))
		if (auto page = m_Network->GetPage())
			page->Update(details);
	if (has(WslDetailKind::Status)) {
		// a copy: GetSystem's is by value
		auto system = m_Monitor.GetSystem();
		m_Status->Update(details, system ? &system->Users : nullptr);
		if (auto page = m_Limits->GetPage())
			page->Update(details);
	}
}

void CWslProcessSheet::SetExited() {
	if (m_Exited)
		return;
	m_Exited = true;
	KillTimer(PollTimerId);
	m_Monitor.Stop();
	m_General->SetExited();
	m_Performance->SetExited();
	m_Status->SetExited();
	m_Limits->SetExited();
	m_Environment->SetExited();
	m_Memory->SetExited();
	m_Threads->SetExited();
	m_Modules->SetExited();
	m_Files->SetExited();
	m_Network->SetExited();
}

void ShowWslProcessProperties(WslProcessProperties props) {
	SheetThread::Start([props = std::move(props)](std::atomic<HWND>& window) mutable {
		CWslProcessSheet sheet(std::move(props));
		SheetThread::Run(sheet, window);
		});
}
