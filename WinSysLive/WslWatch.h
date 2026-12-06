#pragma once

#include <WinSys/Wsl.h>
#include "WslChanges.h"
#include <map>
#include <unordered_set>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>

//
// The WSL distributions and a helper in each running WSL 2 one (WinSys WslProcessMonitor, as root), shared by whoever
// wants Linux processes: the WSL tab, the History recorder while a Linux kind is on, Alerts while a Linux rule is. It
// starts when first acquired and stops (its helpers end) when its last owner lets it go. Which distributions run is
// asked on a thread of its own every few seconds (wsl.exe --list --running, which never starts one); the answer is
// applied on the UI thread (ApplyPoll: helpers started for the distributions that run, gone for those that stopped),
// by Update or by a listener told it arrived. Update, once a refresh (Recorders::OnRefresh, before the views), takes
// each helper's frame (Fresh until the next Update) with its changes (WslChanges: a helper's first frame is the
// baseline, unless the distribution was seen stopped before: its processes started with it), then asks for the next,
// with what the requester (the WSL tab) wants of it. A helper keeps its distribution running, as any process in it
// does: while anyone holds the watcher, a running distribution doesn't idle out. WSL 1 distributions' processes are
// Windows processes. UI thread only, except the poller's hand-over.
//
class WslWatch {
public:
	struct Poll {
		std::vector<WinSys::WslDistro> Distros;
		std::optional<std::vector<std::wstring>> Running;	// nothing: wsl.exe didn't run
	};

	// a running WSL 2 distribution and its helper
	struct Distro {
		std::unique_ptr<WinSys::WslProcessMonitor> Helper;
		WinSys::WslSystem System;	// once the helper said it (HasSystem)
		bool HasSystem{ false };
		WinSys::WslFrame Last;		// the last frame (ReadTime 0: none yet)
		bool Fresh{ false };		// Last came at this refresh's Update
		bool FirstIsBaseline{ true };
		WslChanges Changes;			// Last's, against the frame before it
	};

	// what a frame should have besides the processes (WslProcessMonitor::Request)
	struct Wants {
		bool Threads{ false };
		uint32_t Pid{ 0 };
		WinSys::WslDetailKind Kinds{ WinSys::WslDetailKind::None };
		bool Rollup{ false };
	};

	WslWatch();
	~WslWatch();
	WslWatch(WslWatch const&) = delete;
	WslWatch& operator=(WslWatch const&) = delete;

	// the shared one, started if there's none
	static std::shared_ptr<WslWatch> Acquire();
	// the shared one if someone holds it
	static std::shared_ptr<WslWatch> Current();

	// the window gets the message (no parameters) when a poll's answer arrives, to call ApplyPoll
	void AddListener(HWND hWnd, UINT message);
	void RemoveListener(HWND hWnd);
	// the poller asks again now rather than at its interval
	void PollNow();
	// the poller's answer, if a new one came: the helpers follow it; false if none did
	bool ApplyPoll();
	// the last answer applied; nothing before the first
	[[nodiscard]] std::optional<Poll> const& GetPoll() const {
		return m_Poll;
	}
	// by name: the running WSL 2 distributions with a helper
	[[nodiscard]] std::map<std::wstring, Distro>& GetDistros() {
		return m_Distros;
	}
	[[nodiscard]] Distro* Find(std::wstring const& name);

	// once a refresh: the poll's answer applied, each helper's frame taken and the next asked for
	void Update();
	// what the next frames should have (the WSL tab's, while it's open); none: the processes alone
	void SetRequester(std::function<Wants(std::wstring const& distro)> requester);
	// asks the distribution's helper for a frame now (once it said its system), as the requester wants it
	void Request(std::wstring const& name, Distro& distro);

private:
	std::map<std::wstring, Distro> m_Distros;
	std::optional<Poll> m_Poll;
	std::function<Wants(std::wstring const&)> m_Requester;
	// the WSL 2 distributions a poll found stopped: a helper's first frame there has the processes that started with it
	std::unordered_set<std::wstring> m_SeenStopped;

	std::mutex m_Lock;	// the poller's answer, the listeners and the wake
	std::optional<Poll> m_NewPoll;
	std::vector<std::pair<HWND, UINT>> m_Listeners;
	bool m_PollNow{ false };
	std::condition_variable_any m_Wake;
	std::jthread m_Poller;	// last: stopped before the rest goes
};
