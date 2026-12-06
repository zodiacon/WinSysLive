#pragma once

#include "ProcessInfoEx.h"
#include "IconSource.h"

// Order matters: tabs are created in this order, and Details menu commands map to it (see CMainFrame::s_Tabs)
enum class TabType {
	Processes,
	Services,
	Performance,
	Users,
	Network,
	KernelModules,
	Drivers,	// the driver services (the Services view for drivers)
	Ipc,		// RPC/ALPC
	Zombies,	// zombie processes
	ObjectTypes,
	ObjectManager,	// the object namespace
	PoolTags,
	Disk,		// file I/O by process and file
	History,	// a log of processes and services starting and stopping
	Autoruns,	// what starts by itself
	Devices,	// the device tree
	Events,		// the System and Application event logs
	Wsl,		// the WSL distributions and their Linux processes
	Registry,	// registry operations by process and key
	Threads,	// every process's threads
	Timeline,	// what ran when
};

struct AlertRule;
class LeakWatcher;

// posted to the main window by a process property sheet's page (the sheets run on threads of their own): opens the Object Manager tab at an object
// namespace path; lParam: a new std::wstring, the receiver's to delete
constexpr UINT WM_SHOW_OBJECT_PATH = WM_APP + 0x1E1;

// a row a view offers the command palette's search (IView::GetSearchEntries), found again by its key
struct SearchEntry {
	std::wstring Name, Kind, Detail, Key;
	int Image{ -1 };	// in the frame's image list
};

// the shared 16x16 image list with the app's icons (IIconSource: views should use LVS_SHAREIMAGELISTS)
struct IMainFrame abstract : IIconSource {
	virtual HWND GetHwnd() const = 0;
	virtual CUpdateUIBase& GetUI() = 0;
	virtual void SetStatusText(int index, PCWSTR text) = 0;
	virtual BOOL ShowContextMenu(HMENU hMenu, POINT const& pt, DWORD flags = 0) = 0;

	// the process's icon in the image list (from its executable, cached by path), or the default process icon
	virtual int GetProcessIcon(ProcessInfoEx& process) = 0;
	// the same by the executable's path, for a process that's not in the snapshot (a zombie)
	virtual int GetProcessIcon(std::wstring const& imagePath) = 0;

	// snapshot updated by the frame on every refresh tick, before IView::OnRefresh is called
	virtual ProcessManager& GetProcessManager() = 0;

	// switches to the Processes tab and selects the process
	virtual void GoToProcess(uint32_t pid) = 0;
	// switches to the Kernel Modules tab and selects the module loaded from the file (a Win32 path), or says it isn't loaded
	virtual void GoToKernelModule(std::wstring const& path) = 0;
	// switches to the Drivers tab and selects the driver service whose image is the file, or says there's none
	virtual void GoToDriver(std::wstring const& path) = 0;
	// switches to the WSL tab and selects the Linux process, or says it isn't there anymore
	virtual void GoToLinuxProcess(std::wstring const& distro, uint32_t pid) = 0;
	// the WSL tab, with the distribution of this name or registry ID (WslDistro::Id) selected (both empty: the tab only)
	virtual void GoToWslDistro(std::wstring const& name, std::wstring const& id) = 0;
	// the alert rule dialog with the rule filled in; on OK the rule is added (enabled, saved, the alerts icon shown)
	virtual void AddAlertRule(AlertRule const& rule) = 0;
	// the process rule dialog with the image name filled in; on OK the rule is added, saved and applied to the running ones
	virtual void AddProcessRule(std::wstring const& imageName) = 0;
	// Leak Watch's findings while it's on (Options > Leak Watch); null while it's off
	virtual LeakWatcher const* GetLeakWatcher() const = 0;
};

struct IView abstract {
	virtual CString GetTitle() const = 0;
	virtual HWND GetHwnd() const = 0;

	// notifications from the frame
	virtual void OnActivate(bool /*active*/) {}
	// called on every refresh tick for all views, active or not; inactive views should update data only, not redraw
	virtual void OnRefresh(bool /*active*/) {}
	virtual void OnThemeChanged(bool /*dark*/) {}
	// the font for the view's lists and text (Options > Font), owned by the frame until the next call
	virtual void OnFontChanged(HFONT /*font*/) {}
	// the ProcessColors setting changed (Options > Process Colors)
	virtual void OnProcessColorsChanged() {}
	// the frame moved to a monitor with another DPI: its image list has the new size (the same handle and indices), which
	// the lists that use it are given again so their rows take its height. Called before the views' own child windows
	// get WM_DPICHANGED_AFTERPARENT (and after OnFontChanged, when there's a font of the user's)
	virtual void OnDpiChanged(UINT /*dpi*/) {}
	// the active view, when the frame's message loop is idle: to update commands that depend on the focus
	virtual void OnFrameIdle() {}
	// what's selected, in a few words, for the status bar's Selection pane; empty: nothing (or the view doesn't say). The
	// frame asks the active view while idle and updates the pane when the text changes
	virtual std::wstring GetSelectionText() const { return {}; }
	// the toolbar tooltip of a command whose text depends on the view's state; empty: the command's string resource
	virtual std::wstring GetCommandTip(UINT /*id*/) const { return {}; }
	// whether ID_EDIT_COPY (Ctrl+C, the toolbar's Copy) has something to copy: the selection in the list with the
	// focus. The frame asks while idle, to enable the command
	virtual bool CanCopy() const { return false; }
	// whether the view handles ID_FILE_EXPORT itself (it has no list for the frame's export); the frame asks while idle
	virtual bool CanExport() const { return false; }
	// views listing processes select the process (see IMainFrame::GoToProcess)
	virtual void ShowProcess(uint32_t /*pid*/) {}
	// the Kernel Modules and Drivers views select the module or driver service of the file (see IMainFrame::GoToKernelModule,
	// GoToDriver); false if there's none
	virtual bool ShowKernelModule(std::wstring const& /*path*/) { return false; }
	virtual bool ShowDriver(std::wstring const& /*path*/) { return false; }
	// the Services tab: selects the service (by name), clearing a filter that hides it; false if there's none
	virtual bool ShowService(std::wstring const& /*name*/) { return false; }
	// the WSL tab: selects a distribution's Linux process, clearing a filter that hides it; false if it's not there
	virtual bool ShowLinuxProcess(std::wstring const& /*distro*/, uint32_t /*pid*/) { return false; }
	// the WSL view selects the distribution (by name or registry ID; see IMainFrame::GoToWslDistro); false if none has it
	virtual bool ShowWslDistro(std::wstring const& /*name*/, std::wstring const& /*id*/) { return false; }
	// the Object Manager tab: opens the directory (or the directory of the object) at an object namespace path; false if
	// the tab can't (it reports why in the status line)
	virtual bool ShowObjectPath(std::wstring const& /*path*/) { return false; }
	// Details > Go Back and Go Forward: what's selected, as a key the view takes back in ShowNavigationKey (a PID, a
	// service's name, a path); empty: the tab only
	virtual std::wstring GetNavigationKey() const { return {}; }
	// selects what the key names again, as Go to would (a filter that hides it is cleared); nothing if it's gone
	virtual void ShowNavigationKey(std::wstring const& /*key*/) {}
	// the rows of the tab's own data the command palette's search may find, while it's open (the Events tab's events)
	virtual void GetSearchEntries(std::vector<SearchEntry>& /*entries*/) const {}
	// selects the row of an entry it gave (after the frame activated the tab), clearing a filter that hides it; false if
	// it's gone
	virtual bool ShowSearchEntry(std::wstring const& /*key*/) { return false; }
	// the view's main list, for File > Export List and Copy All Rows (a list in the view with the focus comes first);
	// nullptr if it has none
	virtual HWND GetExportList() { return nullptr; }
	// for a list of the view's that's a TreeListView's: column 0's text of a row (the TreeListView draws that column
	// itself, so the list has none); nullopt for other lists
	virtual std::optional<std::wstring> GetTreeColumnText(HWND /*hList*/, int /*row*/) { return std::nullopt; }
	// saves what the view saves when it's destroyed (columns, splitter...): the session is ending, and no window
	// will be destroyed
	virtual void SaveSettings() {}
};
