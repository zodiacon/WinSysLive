#pragma once

#include <NativeCustomTabView.h>
#include <functional>
#include "WslThreadsPage.h"

struct IMainFrame;

//
// The WSL tab's lower pane: tabs with the details of the selected Linux process (a thread's row selects its process).
// The view says which process (SetProcess) and asks its distribution's helper for the details the active page needs
// (GetWantedKinds) with each frame; the frame that brings them goes to Update. A page changing asks the view to request
// its details at once (the callback given to Init), so it doesn't wait a refresh.
//
class CWslLowerPane : public CNativeCustomTabViewImpl<CWslLowerPane> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslLowerPane", 0, COLOR_APPWORKSPACE)

	// a Linux process: its distribution, PID and start (an ID is reused)
	struct Target {
		std::wstring Distro;
		uint32_t Pid{ 0 };
		uint64_t StartTicks{ 0 };
		bool operator==(Target const&) const = default;
	};

	CWslLowerPane();

	// creates the pages; call after Create. pageChanged: another page is shown (its details to be asked for)
	void Init(IMainFrame* frame, std::function<void()> pageChanged);
	// nothing: no process selected. The pages are emptied until its details come
	void SetProcess(std::optional<Target> target);
	[[nodiscard]] std::optional<Target> const& GetProcess() const {
		return m_Target;
	}
	// what the active page shows
	[[nodiscard]] WinSys::WslDetailKind GetWantedKinds() const;
	// a frame from the target's distribution: its details, if they're the target's, go to the pages
	void Update(WinSys::WslFrame const& frame, WinSys::WslSystem const& system);
	// the tabs' and the pages' lists and filter boxes
	void SetListFont(HFONT font);
	void ResetImageList();
	void SaveColumns() const;
	// the page's list with the focus, and its Copy and filter (the view's commands while the pane has the focus)
	[[nodiscard]] bool HasFocus() const;
	[[nodiscard]] bool CanCopy() const;
	void Copy();
	void FocusFilter();

	// CNativeCustomTabViewImpl
	void OnPageActivated(int page);

private:
	enum Page { ThreadsPage };

	IMainFrame* m_Frame{ nullptr };
	std::function<void()> m_PageChanged;
	std::optional<Target> m_Target;
	CWslThreadsPage m_Threads;
};
