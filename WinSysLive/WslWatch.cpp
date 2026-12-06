#include "pch.h"
#include "WslWatch.h"

using namespace WinSys;

namespace {
	const auto PollInterval = std::chrono::seconds(5);
	std::weak_ptr<WslWatch> s_Current;
}

WslWatch::WslWatch() {
	m_Poller = std::jthread([this](std::stop_token stop) {
		while (!stop.stop_requested()) {
			Poll poll;
			poll.Distros = WslDistros::Enum();
			poll.Running = WslDistros::GetRunning();
			if (stop.stop_requested())
				break;
			std::unique_lock lock(m_Lock);
			m_NewPoll = std::move(poll);
			for (auto& [hWnd, message] : m_Listeners)
				::PostMessage(hWnd, message, 0, 0);
			m_Wake.wait_for(lock, stop, PollInterval, [this] { return std::exchange(m_PollNow, false); });
		}
		});
}

WslWatch::~WslWatch() {
	m_Poller.request_stop();
	m_Poller.join();
	// the helpers' inputs close: they end, and their distributions may idle out
	m_Distros.clear();
}

std::shared_ptr<WslWatch> WslWatch::Acquire() {
	if (auto watch = s_Current.lock())
		return watch;
	auto watch = std::make_shared<WslWatch>();
	s_Current = watch;
	return watch;
}

std::shared_ptr<WslWatch> WslWatch::Current() {
	return s_Current.lock();
}

void WslWatch::AddListener(HWND hWnd, UINT message) {
	std::lock_guard lock(m_Lock);
	m_Listeners.push_back({ hWnd, message });
}

void WslWatch::RemoveListener(HWND hWnd) {
	std::lock_guard lock(m_Lock);
	std::erase_if(m_Listeners, [&](auto& l) { return l.first == hWnd; });
}

void WslWatch::PollNow() {
	{
		std::lock_guard lock(m_Lock);
		m_PollNow = true;
	}
	m_Wake.notify_all();
}

WslWatch::Distro* WslWatch::Find(std::wstring const& name) {
	auto it = m_Distros.find(name);
	return it == m_Distros.end() ? nullptr : &it->second;
}

bool WslWatch::ApplyPoll() {
	{
		std::lock_guard lock(m_Lock);
		if (!m_NewPoll)
			return false;
		m_Poll = std::move(m_NewPoll);
		m_NewPoll.reset();
	}
	// a helper for each running WSL 2 distribution
	std::unordered_set<std::wstring> running;
	if (m_Poll->Running)
		for (auto& name : *m_Poll->Running)
			if (auto d = std::ranges::find(m_Poll->Distros, name, &WslDistro::Name); d != m_Poll->Distros.end() && d->Version >= 2)
				running.insert(name);
	for (auto& d : m_Poll->Distros)
		if (d.Version >= 2 && !running.contains(d.Name))
			m_SeenStopped.insert(d.Name);
	// stopped (or its helper ended: it starts again below)
	std::erase_if(m_Distros, [&](auto& pair) {
		return !running.contains(pair.first) || !pair.second.Helper->IsRunning();
		});
	for (auto& name : running) {
		if (m_Distros.contains(name))
			continue;
		auto helper = std::make_unique<WslProcessMonitor>();
		// as root: the WSL tab's lower pane reads any process's details (the default user's helper only its own processes')
		if (!helper->Start(name, true))
			continue;
		auto& d = m_Distros[name];
		d.Helper = std::move(helper);
		d.FirstIsBaseline = !m_SeenStopped.erase(name);
	}
	return true;
}

void WslWatch::SetRequester(std::function<Wants(std::wstring const&)> requester) {
	m_Requester = std::move(requester);
}

void WslWatch::Request(std::wstring const& name, Distro& distro) {
	if (!distro.Helper->IsRunning() || !distro.HasSystem)
		return;
	auto wants = m_Requester ? m_Requester(name) : Wants{};
	distro.Helper->Request(wants.Threads, wants.Pid, wants.Kinds, wants.Rollup);
}

void WslWatch::Update() {
	ApplyPoll();
	for (auto& [name, d] : m_Distros) {
		d.Fresh = false;
		if (!d.Helper->IsRunning())
			continue;	// the next poll starts it again, if its distribution still runs
		if (!d.HasSystem)
			if (auto system = d.Helper->GetSystem()) {
				d.System = std::move(*system);
				d.HasSystem = true;
			}
		if (auto frame = d.Helper->TakeFrame()) {
			d.Last = std::move(*frame);
			d.Fresh = true;
			d.Changes.Apply(d.Last, d.System.ClockTicks, d.FirstIsBaseline);
		}
		Request(name, d);
	}
}
