// MainFrm.cpp : implmentation of the CMainFrame class
//
/////////////////////////////////////////////////////////////////////////////

#include "pch.h"
#include "resource.h"

#include "aboutdlg.h"
#include "MainFrm.h"
#include "AppSettings.h"
#include "ListMenu.h"
#include "ProcessSheet.h"
#include "ExplorerMenu.h"
#include "ProcessColorsDlg.h"
#include "SymbolSettingsDlg.h"
#include "FirmwareDlg.h"
#include "LogonSessionsDlg.h"
#include "PageFilesDlg.h"
#include "SystemInfoDlg.h"
#include "SnapshotDlg.h"
#include "NetworkInfoDlg.h"
#include "CommandPaletteDlg.h"
#include "AlertsDlg.h"
#include "DevicesView.h"
#include "DeviceResourcesDlg.h"
#include "PEFileDlg.h"
#include "WindowsPage.h"
#include <WinSys/KernelModules.h>
#include <WinSys/ServiceManager.h>
#include <WinSys/Connections.h>
#include "EtwSessionsDlg.h"
#include "KernelCallbacksDlg.h"
#include "CertificatesDlg.h"
#include "SearchOnline.h"
#include "WindowStationsDlg.h"
#include "PowerRequestsDlg.h"
#include "RamDlg.h"
#include "NetworkSharesDlg.h"
#include "PipesDlg.h"
#include "PackagesDlg.h"
#include "FirewallDlg.h"
#include "ComRegistrationDlg.h"
#include "DcomDlg.h"
#include "VirtualMachinesDlg.h"
#include "ServiceInstallDlg.h"
#include "VirusTotalDlg.h"
#include "HighlightDlg.h"
#include "Highlight.h"
#include "VirusTotalChecker.h"
#include "FormatHelper.h"
#include "ListExport.h"
#include "RunDlg.h"
#include "AddressResolver.h"
#include <ClipboardHelper.h>
#include "WTLHelper.h"
#include <IconHelper.h>
#include <ToolbarHelper.h>
#include <WinSys/SecurityHelper.h>
#include <WinSys/Helpers.h>
#include <WinSys/MemoryLists.h>
#include <WinSys/Power.h>
#include "UpdateChecker.h"
#include "UpdateDlg.h"
#include "TrayIconsDlg.h"
#include "ProcessRulesDlg.h"
#include <WinSys/LogonTask.h>
#include "SettingsTransfer.h"
#include "Recorders.h"
#include "NetworkTracking.h"
#include "IntervalText.h"
#include "GlobalHotKey.h"
#include "UpdateIntervalDlg.h"
#include "HotKeyDlg.h"
#include <DpiHelper.h>

namespace {
	std::wstring ExePath() {
		WCHAR path[MAX_PATH];
		::GetModuleFileName(nullptr, path, _countof(path));
		return path;
	}

	bool SameFile(std::wstring a, std::wstring b) {
		return _wcsicmp(a.c_str(), b.c_str()) == 0;
	}

	// the frame's images, in their image list order (the process icons follow them)
	const UINT s_Icons[] = {
		IDI_PROCESSES, IDI_SERVICES, IDI_PERFORMANCE, IDI_USERS, IDI_USER, IDI_NETWORK, IDI_RUN, IDI_KILL,
		IDI_HANDLES, IDI_MODULES, IDI_THREADS,
		// object types, for the Handles tab
		IDI_OBJECT, IDI_GRAPHICS, IDI_FILE, IDI_DESKTOP, IDI_DEVICE, IDI_EVENT, IDI_KEY, IDI_ALPC, IDI_MUTEX, IDI_SEMAPHORE, IDI_TIMER,
		IDI_DIRECTX, IDI_ETW, IDI_DIRECTORY, IDI_PORT, IDI_SECTION, IDI_SESSION, IDI_TOKEN, IDI_WINSTA, IDI_JOB,
		// thread states, for the Threads tab
		IDI_PAUSE, IDI_CONTINUE, IDI_MEMORY,
		// mapping types, for the Modules tab
		IDI_MODULE_IMAGE, IDI_MODULE_DATA,
		// the Kernel Modules and Drivers tabs; Kernel Modules' drivers
		IDI_ATOM, IDI_DRIVER, IDI_SYSTEM_DRIVER,
		// the Zombie Processes tab
		IDI_PROCESS_KILL,
		// the Object Manager tab
		IDI_SYMLINK, IDI_OBJECTS,
		// the Pool Tags tab
		IDI_POOLTAGS,
		// the Disk tab
		IDI_HARDDISK,
		// the History tab
		IDI_HISTORY,
		// the Autoruns tab, and its entries without an icon of their own
		IDI_AUTORUNS, IDI_RUN_COMMAND,
		// the WSL tab
		IDI_WSL,
		// the Registry tab
		IDI_REGISTRY,
		// the Certificate Stores dialog's Local Machine
		IDI_SYSINFO,
		// the Timeline tab
		IDI_CHART,
	};

	// the system's stock icons in the image list too (GetIconIndex(SystemIconId(IDI_WARNING)))
	// (the Events tab's levels: GetIconIndex of one that isn't listed here is -1, no icon)
	const PCWSTR s_SystemIcons[] = { IDI_WARNING, IDI_ERROR, IDI_INFORMATION };

	// commands that belong to a view (process tree, kill) are routed to the active view; views enable them
	const ToolBarButtonInfo s_ToolBarButtons[] = {
		{ ID_NAV_BACK, IDI_BACK },	// Details > Go Back and Go Forward (enabled by UpdateNavCommands)
		{ ID_NAV_FORWARD, IDI_FORWARD },
		{ 0 },
		{ ID_VIEW_PAUSE, IDI_PAUSE },
		{ ID_VIEW_REFRESH, IDI_REFRESH },
		{ 0 },
		{ ID_VIEW_PROCESSTREE, IDI_TREE, BTNS_CHECK },
		{ ID_VIEW_LOWERPANE, IDI_LOWERPANE, BTNS_CHECK },
		{ ID_KILL, IDI_DELETE },	// the process, thread or handle selected in the list with the focus
		{ ID_EDIT_COPY, IDI_COPY },	// the selection in the list (or edit box) with the focus
		{ 0 },
		{ ID_FIND_WINDOW, IDI_TARGET },	// dragged onto a window, not clicked (CWindowFinder)
		{ 0 },
		// the tabs, as their Details menu commands (checked: open); in CMainFrame::s_Tabs order
		{ ID_VIEW_PROCESSES, IDI_PROCESSES, BTNS_CHECK },
		{ ID_VIEW_THREADS, IDI_THREADS, BTNS_CHECK },
		{ ID_VIEW_SERVICES, IDI_SERVICES, BTNS_CHECK },
		{ ID_VIEW_PERFORMANCE, IDI_PERFORMANCE, BTNS_CHECK },
		{ ID_VIEW_USERS, IDI_USERS, BTNS_CHECK },
		{ ID_VIEW_NETWORK, IDI_NETWORK, BTNS_CHECK },
		{ ID_VIEW_KERNELMODULES, IDI_ATOM, BTNS_CHECK },
		{ ID_VIEW_DRIVERS, IDI_DRIVER, BTNS_CHECK },
		{ ID_VIEW_IPC, IDI_ALPC, BTNS_CHECK },
		{ ID_VIEW_ZOMBIES, IDI_PROCESS_KILL, BTNS_CHECK },
		{ ID_VIEW_OBJECTTYPES, IDI_OBJECT, BTNS_CHECK },
		{ ID_VIEW_OBJECTMANAGER, IDI_OBJECTS, BTNS_CHECK },
		{ ID_VIEW_POOLTAGS, IDI_POOLTAGS, BTNS_CHECK },
		{ ID_VIEW_DISK, IDI_HARDDISK, BTNS_CHECK },
		{ ID_VIEW_REGISTRY, IDI_REGISTRY, BTNS_CHECK },
		{ ID_VIEW_HISTORY, IDI_HISTORY, BTNS_CHECK },
		{ ID_VIEW_TIMELINE, IDI_CHART, BTNS_CHECK },
		{ ID_VIEW_AUTORUNS, IDI_AUTORUNS, BTNS_CHECK },
		{ ID_VIEW_DEVICES, IDI_DEVICE, BTNS_CHECK },
		{ ID_VIEW_WSL, IDI_WSL, BTNS_CHECK },
		{ ID_VIEW_EVENTS, IDI_EVENT, BTNS_CHECK },
	};
	const int ToolBarIconSize = 24;	// at 96 DPI

	// pane widths come from the panes' string resources
	// (the Updates pane's is set for its icon too: UpdatePausePane)
	// (the Selection pane's is set for its text: UpdateSelectionPane)
	int s_Panes[] = { ID_DEFAULT_PANE, ID_PANE_SELECTION, ID_PANE_UPDATES, ID_PANE_PROCESSES, ID_PANE_THREADS, ID_PANE_CPU, ID_PANE_ELEVATION };

	// an executable's icon in a size (ExtractIconEx's small icons are of the system DPI)
	HICON ExtractFileIcon(std::wstring const& path, int size) {
		HICON hIcon = nullptr;
		return SUCCEEDED(::SHDefExtractIcon(path.c_str(), 0, 0, &hIcon, nullptr, size)) ? hIcon : nullptr;
	}

	HICON LoadDefaultProcessIcon(int size) {
		HICON hIcon = nullptr;
		return SUCCEEDED(::LoadIconWithScaleDown(nullptr, IDI_APPLICATION, size, size, &hIcon)) ? hIcon : nullptr;
	}
}

BOOL CMainFrame::PreTranslateMessage(MSG* pMsg) {
	// keys that edit text belong to an edit control with the focus (a filter box, a label being edited), not to the
	// accelerators: Space (pause), Delete (kill), and the clipboard and undo keys (Ctrl+C is Copy)
	if (pMsg->message == WM_KEYDOWN) {
		auto key = pMsg->wParam;
		bool ctrl = ::GetKeyState(VK_CONTROL) < 0;
		bool editing = (!ctrl && (key == VK_SPACE || key == VK_DELETE))
			|| (ctrl && (key == 'C' || key == 'V' || key == 'X' || key == 'A' || key == 'Z' || key == 'Y'));
		WCHAR className[16];
		if (editing && ::GetClassName(::GetFocus(), className, _countof(className)) && ::_wcsicmp(className, WC_EDIT) == 0)
			return FALSE;
	}

	// the modeless Find Handle or DLL dialog's keys (Tab, Enter, Escape) before the frame's accelerators
	if (m_FindDlg && m_FindDlg->IsWindow() && m_FindDlg->IsDialogMessage(pMsg))
		return TRUE;

	// Escape cancels dragging the window finder (the keys go to the focus, not the toolbar holding the capture)
	if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_ESCAPE && m_WindowFinder.IsDragging()) {
		m_WindowFinder.Cancel();
		return TRUE;
	}

	if (CFrameWindowImpl<CMainFrame>::PreTranslateMessage(pMsg))
		return TRUE;

	return m_Tabs.PreTranslateMessage(pMsg);
}

LRESULT CMainFrame::OnToolTipText(int idCtrl, LPNMHDR hdr, BOOL& bHandled) {
	// the toolbar's commands whose tooltips the active view words (Kill: what it acts on); the rest are the string
	// resources' (CFrameWindowImpl)
	auto di = reinterpret_cast<NMTTDISPINFOW*>(hdr);
	if ((di->uFlags & TTF_IDISHWND) || idCtrl != ID_KILL) {
		bHandled = FALSE;
		return 0;
	}
	if (m_ActiveView)
		m_TipText = m_ActiveView->GetCommandTip(idCtrl);
	if (m_TipText.empty())
		m_TipText = L"Kill (Del)";
	// never with TTF_DI_SETITEM (as CFrameWindowImpl's handler sets it), so the tooltip asks every time: the text a
	// view gives depends on its state
	di->lpszText = m_TipText.data();
	return 0;
}

bool CMainFrame::CanCopy() const {
	// a filter box's selected text, or what the active view has selected
	auto focus = ::GetFocus();
	WCHAR name[16];
	if (focus && ::GetClassName(focus, name, _countof(name)) && ::_wcsicmp(name, L"Edit") == 0) {
		DWORD start = 0, end = 0;
		::SendMessage(focus, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
		return start != end;
	}
	return m_ActiveView && m_ActiveView->CanCopy();
}

LRESULT CMainFrame::OnEditCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& bHandled) {
	auto focus = ::GetFocus();
	WCHAR name[16];
	if (focus && ::GetClassName(focus, name, _countof(name)) && ::_wcsicmp(name, L"Edit") == 0) {
		::SendMessage(focus, WM_COPY, 0, 0);
		return 0;
	}
	// the view's own Copy
	bHandled = FALSE;
	return 0;
}

BOOL CMainFrame::OnIdle() {
	// the active view's commands may depend on the focus, which changes without telling the views
	if (m_ActiveView)
		m_ActiveView->OnFrameIdle();
	// the selection changes without telling the frame, and so does the active view
	UpdateSelectionPane();
	bool list = GetExportList() != nullptr;
	// a view without a list may export its own way (the History tab saves its log)
	UIEnable(ID_FILE_EXPORT, list || (m_ActiveView && m_ActiveView->CanExport()));
	UIEnable(ID_EDIT_COPYALL, list);
	UIEnable(ID_EDIT_COPY, CanCopy());
	UIUpdateToolBar();
	return FALSE;
}

LRESULT CMainFrame::OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	bool elevated = WinSys::SecurityHelper::IsRunningElevated();

	InitImageList();
	InitToolBar(elevated);
	InitStatusBar();

	m_hWndClient = m_Tabs.Create(m_hWnd, rcDefault, NULL, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, WS_EX_CLIENTEDGE);
	m_Tabs.SetImageList(m_Images);

	if (elevated) {
		CString title;
		GetWindowText(title);
		SetWindowText(title + L" (Administrator)");
		RemoveRunAsAdminMenuItem();
	}

	UIAddMenu(GetMenu());
	// the Users tab's, enabled while it's active (it may not be open)
	UIEnable(ID_USERS_GROUPBYACCOUNT, false);
	UIEnable(ID_THREADS_HIDEIDLE, false);
	UIEnable(ID_THREADS_HIDEIDLEPROCESS, false);
	UIEnable(ID_TIMELINE_HIDETHROUGHOUT, false);
	UIEnable(ID_TIMELINE_FIT, false);
	UIEnable(ID_THREADS_GROUPBYPROCESS, false);
	UIEnable(ID_TIMELINE_GROUPBYPARENT, false);
	UIEnable(ID_TIMELINE_GROUPBYUSER, false);

	// register object for message filtering and idle updates
	CMessageLoop* pLoop = _Module.GetMessageLoop();
	ATLASSERT(pLoop != NULL);
	pLoop->AddMessageFilter(this);
	pLoop->AddIdleHandler(this);

	// initial snapshot, so views have data when created; CPU usage is only valid from the next update
	m_ProcessManager.Update();
	RecordHistory();
	UpdateStatusBar();
	// before the views, so an open History tab shows the frame's recorder from the start
	if (AppSettings::Get().RecordFromStartup())
		m_Recorders.Start(m_ProcessManager);
	UISetCheck(ID_OPTIONS_RECORDFROMSTARTUP, AppSettings::Get().RecordFromStartup());
	UISetCheck(ID_OPTIONS_LEAKWATCH, AppSettings::Get().LeakWatch());

	CreateTabs();

	auto& settings = AppSettings::Get();
	ShowToolBar(settings.ToolBar());
	ShowStatusBar(settings.StatusBar());
	UpdateThemeChecks();
	SetDarkMode(WantsDarkMode());
	// without a font of their own, the views keep their controls' default fonts
	if (settings.Font().lfFaceName[0])
		ApplyFont();
	UIEnable(ID_OPTIONS_DEFAULTFONT, settings.Font().lfFaceName[0] != 0);
	SymbolEngine::Get().SetSearchPath(BuildSymbolSearchPath(CSymbolSettingsDlg::LoadOptions()));
	SymbolEngine::Get().Enable(settings.ResolveSymbols());
	UISetCheck(ID_OPTIONS_RESOLVESYMBOLS, settings.ResolveSymbols());
	AddressResolver::Get().Enable(settings.ResolveAddresses());
	UISetCheck(ID_OPTIONS_RESOLVEADDRESSES, settings.ResolveAddresses());
	VirusTotalChecker::Get().SetApiKey(VirusTotalChecker::Unprotect(settings.VirusTotalKey()));
	VirusTotalChecker::Get().SetRequestsPerMinute(settings.VirusTotalRate());

	// Other's check mark a bullet, as the fixed intervals' (SetUpdateInterval)
	CMenuItemInfo mii;
	mii.fMask = MIIM_FTYPE;
	if (::GetMenuItemInfo(GetMenu(), ID_UPDATEINTERVAL_OTHER, FALSE, &mii)) {
		mii.fType |= MFT_RADIOCHECK;
		::SetMenuItemInfo(GetMenu(), ID_UPDATEINTERVAL_OTHER, FALSE, &mii);
	}
	SetUpdateInterval(settings.UpdateInterval());
	// a key another program took since stays unregistered (and the setting kept): Options > Global Hotkey says so
	SetGlobalHotKey((WORD)settings.GlobalHotKey());

	// an elevated instance still gets these from the shell and a second, non-elevated instance (UIPI)
	::ChangeWindowMessageFilterEx(m_hWnd, s_TaskbarCreated, MSGFLT_ALLOW, nullptr);
	::ChangeWindowMessageFilterEx(m_hWnd, ActivateMessage, MSGFLT_ALLOW, nullptr);
	// files dropped on the window open in Image Details; the app runs elevated, and without these UIPI drops the drag
	// from a non-elevated Explorer (WM_COPYGLOBALDATA, 0x49, carries the file list)
	for (UINT msg : { (UINT)WM_DROPFILES, (UINT)WM_COPYDATA, 0x0049u })
		::ChangeWindowMessageFilterEx(m_hWnd, msg, MSGFLT_ALLOW, nullptr);
	::DragAcceptFiles(m_hWnd, TRUE);
	m_TrayIcons.Init(m_hWnd, WM_TRAYICON);
	ApplyTrayIcons(CTrayIcons::Load());
	m_Alerts.SetRules(CAlerts::Load());
	m_ProcessRules.SetRules(CProcessRules::Load());
	m_AlertIcon.Init(m_hWnd, WM_TRAYICON);
	m_AlertIcon.Show(m_Alerts.AnyEnabled());
	UISetCheck(ID_OPTIONS_MINIMIZETOTRAY, settings.MinimizeToTray());
	UISetCheck(ID_OPTIONS_CLOSETOTRAY, settings.CloseToTray());
	if (settings.AlwaysOnTop())
		SetWindowPos(HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	UISetCheck(ID_OPTIONS_ALWAYSONTOP, settings.AlwaysOnTop());
	UISetCheck(ID_OPTIONS_SINGLEINSTANCE, settings.SingleInstance());
	// the registry is the state: another copy of the exe may have set it
	UISetCheck(ID_OPTIONS_EXPLORERLOCKS, ExplorerMenu::IsRegistered());
	UpdateSearchEngineChecks();
	// changing it writes to HKLM
	bool replaced = IsTaskManagerReplaced();
	UISetCheck(ID_OPTIONS_REPLACETASKMANAGER, replaced);
	UIEnable(ID_OPTIONS_REPLACETASKMANAGER, elevated);
	// the elevated start's task: for a replacement made before it existed, another user's, or a moved exe
	if (elevated && replaced) {
		auto action = WinSys::LogonTask::GetAction(TaskManagerTaskName());
		if (!action || !SameFile(action->Path, ExePath()))
			RegisterTaskManagerTask();
	}
	// SeProfileSingleProcessPrivilege
	for (UINT id = ID_MEMORY_EMPTYWORKINGSETS; id <= ID_MEMORY_PURGELOWSTANDBY; id++)
		UIEnable(id, elevated);
	UIEnable(ID_SYSTEM_RAM, elevated);
	// what the hardware and the firmware allow (the firmware's setup: known only when elevated)
	UIEnable(ID_COMPUTER_SLEEP, WinSys::Power::CanSleep());
	UIEnable(ID_COMPUTER_HIBERNATE, WinSys::Power::CanHibernate());
	UIEnable(ID_COMPUTER_FIRMWARE, elevated && WinSys::Power::CanRestartToFirmware());

	UpdateStartupUI();
	UISetCheck(ID_OPTIONS_CHECKUPDATES, settings.CheckForUpdates() != 0);
	// once a day at most, when asked to
	if (settings.CheckForUpdates()) {
		int64_t last = _wcstoi64(settings.LastUpdateCheck().c_str(), nullptr, 10), now;
		::GetSystemTimeAsFileTime((FILETIME*)&now);
		if (now - last > 24 * 3600 * 10000000LL)
			UpdateChecker::CheckAsync(m_hWnd, false);
	}

	m_Started = true;
	return 0;
}

void CMainFrame::ApplyTrayIcons(CTrayIcons::Modes const& modes) {
	m_TrayIcons.Apply(modes);
	bool any = m_TrayIcons.AnyShown();
	// a window hidden in the tray would have no way back
	if (!any && !IsWindowVisible())
		RestoreWindow();
	UIEnable(ID_OPTIONS_MINIMIZETOTRAY, any);
	UIEnable(ID_OPTIONS_CLOSETOTRAY, any);
}

void CMainFrame::RestoreWindow() {
	if (!IsWindowVisible())
		ShowWindow(SW_SHOW);
	if (IsIconic())
		ShowWindow(SW_RESTORE);
	SetForegroundWindow(m_hWnd);
}

LRESULT CMainFrame::OnSize(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled) {
	// minimized to the tray: the window goes from the taskbar, the icon brings it back
	if (wParam == SIZE_MINIMIZED && m_TrayIcons.AnyShown() && AppSettings::Get().MinimizeToTray())
		ShowWindow(SW_HIDE);
	bHandled = FALSE;	// the frame's layout
	return 0;
}

LRESULT CMainFrame::OnSysCommand(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled) {
	// the close button, Alt+F4, the taskbar's Close Window. Exit, restarts and other programs send WM_CLOSE, which exits.
	// Minimized first, so the window's in the state Minimize to Tray leaves it (its Find dialog goes with it, which
	// hiding an owner doesn't do)
	if ((wParam & 0xFFF0) == SC_CLOSE && m_TrayIcons.AnyShown() && AppSettings::Get().CloseToTray()) {
		ShowWindow(SW_MINIMIZE);
		ShowWindow(SW_HIDE);
		return 0;
	}
	bHandled = FALSE;
	return 0;
}

LRESULT CMainFrame::OnDpiChanged(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	// moved to a monitor with another DPI (or its DPI changed): the size Windows suggests for the new DPI. The child
	// windows get WM_DPICHANGED_AFTERPARENT after this (the lists scale their columns then, the filter boxes resize)
	auto rc = reinterpret_cast<RECT const*>(lParam);
	SetWindowPos(nullptr, rc, SWP_NOZORDER | SWP_NOACTIVATE);

	UpdateImageList();
	m_Tabs.SetImageList(m_Images);
	UpdateToolBar();
	InitMenu(GetMenu());
	// the pane widths for the status bar's font at the new DPI
	m_StatusBar.SetPanes(s_Panes, _countof(s_Panes), false);
	m_PaneIconSize = 0;	// the Updates pane's width and icons again
	UpdatePausePane();
	UpdateSelectionPane(true);
	UpdateStatusBar();
	// a font of the user's choice, at the new DPI (the views' default fonts follow the DPI by themselves)
	if (!m_Font.IsNull())
		ApplyFont();
	auto dpi = DpiHelper::GetDpi(m_hWnd);
	for (auto& v : m_Views)
		v.View->OnDpiChanged(dpi);
	UpdateLayout();
	return 0;
}

LRESULT CMainFrame::OnTrayIcon(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	switch ((UINT)lParam) {
		case WM_LBUTTONUP:
			// the click made the taskbar the foreground window, so there's no telling whether the window was in front:
			// it comes back, or to the front (the menu's Hide sends it away)
			RestoreWindow();
			break;

		case WM_RBUTTONUP:
			ShowTrayMenu();
			break;

		case NIN_BALLOONUSERCLICK:
			// an alert's balloon: the window, and the process the last alert was about if it still runs
			RestoreWindow();
			if (m_LastAlert.Running && m_LastAlert.Pid && !m_LastAlert.Distro.empty())
				GoToLinuxProcess(m_LastAlert.Distro, m_LastAlert.Pid);
			else if (m_LastAlert.Running && m_LastAlert.Pid)
				GoToProcess(m_LastAlert.Pid);
			break;
	}
	return 0;
}

void CMainFrame::ShowTrayMenu() {
	CMenu menu;
	menu.CreatePopupMenu();
	bool shown = IsWindowVisible() && !IsIconic();
	menu.AppendMenu(MF_STRING, ID_TRAY_SHOW, shown ? L"&Hide WinSysLive" : L"&Show WinSysLive");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (m_Paused ? MF_CHECKED : 0), ID_VIEW_PAUSE, L"&Pause Updates");
	menu.AppendMenu(MF_STRING | (AppSettings::Get().AlwaysOnTop() ? MF_CHECKED : 0), ID_OPTIONS_ALWAYSONTOP, L"Always on &Top");
	menu.AppendMenu(MF_STRING, ID_OPTIONS_TRAYICON, L"Tray &Icons...");
	menu.AppendMenu(MF_STRING, ID_OPTIONS_ALERTS, L"&Alerts...");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_APP_EXIT, L"E&xit");
	menu.SetMenuDefaultItem(ID_TRAY_SHOW);
	InitMenu(menu);

	// so the menu closes when the user clicks elsewhere
	SetForegroundWindow(m_hWnd);
	POINT pt;
	::GetCursorPos(&pt);
	ShowContextMenu(menu, pt, TPM_RIGHTBUTTON);
	PostMessage(WM_NULL);
}

LRESULT CMainFrame::OnTrayShow(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (IsWindowVisible() && !IsIconic())
		ShowWindow(SW_MINIMIZE);	// to the tray, with Minimize to Tray
	else
		RestoreWindow();
	return 0;
}

LRESULT CMainFrame::OnTaskbarCreated(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// Explorer restarted, without the icons
	m_TrayIcons.AddAgain();
	m_AlertIcon.AddAgain();
	return 0;
}

LRESULT CMainFrame::OnActivateMessage(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	RestoreWindow();
	return 0;
}

LRESULT CMainFrame::OnAlerts(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CAlertsDlg dlg(m_Alerts, [this] { m_AlertIcon.Show(m_Alerts.AnyEnabled()); }, [this](uint32_t pid, std::wstring const& distro) {
		RestoreWindow();
		if (distro.empty())
			GoToProcess(pid);
		else
			GoToLinuxProcess(distro, pid);
		});
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnProcessRules(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CProcessRulesDlg dlg(m_ProcessRules, m_ProcessManager);
	dlg.DoModal(m_hWnd);
	return 0;
}

void CMainFrame::AddProcessRule(std::wstring const& imageName) {
	ProcessRule rule;
	rule.Pattern = imageName;
	CProcessRuleDlg dlg(rule);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return;
	auto rules = m_ProcessRules.GetRules();
	rules.push_back(dlg.GetRule());
	CProcessRules::Save(rules);
	m_ProcessRules.SetRules(rules);
	m_ProcessRules.ApplyToRunning(m_ProcessManager, rules.back());
}

void CMainFrame::AddAlertRule(AlertRule const& rule) {
	CAlertRuleDlg dlg(rule);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return;
	auto rules = m_Alerts.GetRules();
	rules.push_back(dlg.GetRule());
	CAlerts::Save(rules);
	m_Alerts.SetRules(std::move(rules));
	m_AlertIcon.Show(m_Alerts.AnyEnabled());
}

void CMainFrame::ShowAlerts(std::vector<AlertEvent> const& events) {
	if (events.empty())
		return;
	m_LastAlert = events.back();
	// a balloon holds 255 characters: the first alerts, and how many more
	std::wstring text;
	size_t shown = 0;
	for (auto& e : events) {
		if (text.size() + e.Text.size() > 200)
			break;
		text += (text.empty() ? L"" : L"\n") + e.Text;
		shown++;
	}
	if (shown < events.size())
		text += std::format(L"\n...and {} more (Options > Alerts...)", events.size() - shown);
	m_AlertIcon.Notify(events.size() == 1 ? L"WinSysLive alert" : std::format(L"{} WinSysLive alerts", events.size()), text);
}

LRESULT CMainFrame::OnTrayIconOption(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CTrayIconsDlg dlg(CTrayIcons::Load());
	if (dlg.DoModal(m_hWnd) == IDOK) {
		CTrayIcons::Save(dlg.GetModes());
		ApplyTrayIcons(dlg.GetModes());
	}
	return 0;
}

LRESULT CMainFrame::OnLeakWatch(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	bool on = !settings.LeakWatch();
	settings.LeakWatch(on);
	settings.Save();
	UISetCheck(ID_OPTIONS_LEAKWATCH, on);
	// off: the samples go (on again, the 10 minutes start over); on: the first sample at the next update
	m_LeakWatcher.Clear();
	return 0;
}

LeakWatcher const* CMainFrame::GetLeakWatcher() const {
	return AppSettings::Get().LeakWatch() ? &m_LeakWatcher : nullptr;
}

LRESULT CMainFrame::OnRecordFromStartup(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	bool on = !settings.RecordFromStartup();
	settings.RecordFromStartup(on);
	settings.Save();
	UISetCheck(ID_OPTIONS_RECORDFROMSTARTUP, on);
	if (!on) {
		// the open tabs keep theirs
		m_Recorders.Stop();
		return 0;
	}
	// from now on, and from the start next time
	m_Recorders.Start(m_ProcessManager);
	if (auto error = m_Recorders.GetTrackerError())
		AtlMessageBox(m_hWnd, error == ERROR_ACCESS_DENIED
			? L"History is recorded from now on, and from the start next time.\n\n"
				L"RPC/ALPC, Disk and network traffic need administrator rights: run WinSysLive as administrator to record them too."
			: std::format(L"History is recorded from now on. RPC/ALPC, Disk or network recording failed to start: {}", WinSys::Helpers::GetErrorText(error)).c_str(),
			IDR_MAINFRAME, MB_ICONINFORMATION);
	return 0;
}

LRESULT CMainFrame::OnMinimizeToTray(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	settings.MinimizeToTray(!settings.MinimizeToTray());
	settings.Save();
	UISetCheck(ID_OPTIONS_MINIMIZETOTRAY, settings.MinimizeToTray());
	return 0;
}

LRESULT CMainFrame::OnCloseToTray(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	settings.CloseToTray(!settings.CloseToTray());
	settings.Save();
	UISetCheck(ID_OPTIONS_CLOSETOTRAY, settings.CloseToTray());
	return 0;
}

LRESULT CMainFrame::OnAlwaysOnTop(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	bool top = !settings.AlwaysOnTop();
	settings.AlwaysOnTop(top);
	settings.Save();
	SetWindowPos(top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	SetProcessPropertiesTopmost(top);
	UISetCheck(ID_OPTIONS_ALWAYSONTOP, top);
	return 0;
}

LRESULT CMainFrame::OnSingleInstance(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// read by the next instance started (ActivateRunningInstance)
	auto& settings = AppSettings::Get();
	settings.SingleInstance(!settings.SingleInstance());
	settings.Save();
	UISetCheck(ID_OPTIONS_SINGLEINSTANCE, settings.SingleInstance());
	return 0;
}

LRESULT CMainFrame::OnResolveAddresses(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	bool resolve = !settings.ResolveAddresses();
	settings.ResolveAddresses(resolve);
	settings.Save();
	// shared with the property sheets' threads, whose TCP/IP pages show the change on their next sample
	AddressResolver::Get().Enable(resolve);
	UISetCheck(id, resolve);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
	return 0;
}

namespace {
	PCWSTR const TaskManagerOptionsKey = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\taskmgr.exe";

	std::wstring Lowercase(std::wstring text) {
		::CharLowerBuff(text.data(), (DWORD)text.size());
		return text;
	}
}

namespace {
	const PCWSTR RunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
	const PCWSTR RunValue = L"WinSysLive";

	// per user, as its logon trigger is: "WinSysLive Startup (user)"
	std::wstring ElevatedTaskName() {
		WCHAR user[256];
		DWORD size = _countof(user);
		if (!::GetUserName(user, &size))
			user[0] = 0;
		return std::format(L"WinSysLive Startup ({})", user);
	}
}

bool CMainFrame::IsRunElevatedAtStartup() {
	WCHAR exe[MAX_PATH];
	::GetModuleFileName(nullptr, exe, _countof(exe));
	auto action = WinSys::LogonTask::GetAction(ElevatedTaskName());
	return action && SameFile(action->Path, exe);
}

void CMainFrame::UpdateStartupUI() {
	bool elevated = WinSys::SecurityHelper::IsRunningElevated();
	bool task = IsRunElevatedAtStartup();
	UISetCheck(ID_OPTIONS_RUNATSTARTUP, IsRunAtStartup());
	UISetCheck(ID_OPTIONS_RUNELEVATED, task);
	// the task needs elevation to change; while it's on, the plain entry would start a second instance
	UIEnable(ID_OPTIONS_RUNELEVATED, elevated);
	UIEnable(ID_OPTIONS_RUNATSTARTUP, elevated || !task);
}

LRESULT CMainFrame::OnRunElevatedAtStartup(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool ok;
	if (IsRunElevatedAtStartup())
		ok = WinSys::LogonTask::Delete(ElevatedTaskName());
	else {
		WCHAR exe[MAX_PATH];
		::GetModuleFileName(nullptr, exe, _countof(exe));
		ok = WinSys::LogonTask::Register(ElevatedTaskName(), exe, L"/minimized", true,
			L"Starts WinSysLive elevated and minimized when you sign in (Options > Run at Windows Startup (Elevated)).");
		// one or the other
		if (ok && IsRunAtStartup())
			SetRunAtStartup(false);
	}
	if (!ok)
		AtlMessageBox(m_hWnd, std::format(L"Changing the startup task failed: {}", WinSys::Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
	UpdateStartupUI();
	return 0;
}

bool CMainFrame::IsRunAtStartup() {
	WCHAR exe[MAX_PATH], value[MAX_PATH * 2];
	::GetModuleFileName(nullptr, exe, _countof(exe));
	DWORD size = sizeof(value);
	if (::RegGetValue(HKEY_CURRENT_USER, RunKey, RunValue, RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS)
		return false;
	std::wstring v(value), e(exe);
	::CharLowerBuff(v.data(), (DWORD)v.size());
	::CharLowerBuff(e.data(), (DWORD)e.size());
	return v.find(e) != std::wstring::npos;
}

bool CMainFrame::SetRunAtStartup(bool run) {
	CRegKey key;
	if (key.Open(HKEY_CURRENT_USER, RunKey, KEY_SET_VALUE) != ERROR_SUCCESS)
		return false;
	if (!run)
		return key.DeleteValue(RunValue) == ERROR_SUCCESS;
	WCHAR exe[MAX_PATH];
	::GetModuleFileName(nullptr, exe, _countof(exe));
	return key.SetStringValue(RunValue, std::format(L"\"{}\" /minimized", exe).c_str()) == ERROR_SUCCESS;
}

void CMainFrame::SaveAllSettings() {
	for (auto& v : m_Views)
		v.View->SaveSettings();
	SaveSettings();
}

LRESULT CMainFrame::OnRunAtStartup(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool run = !IsRunAtStartup();
	if (!SetRunAtStartup(run))
		AtlMessageBox(m_hWnd, std::format(L"Changing the startup entry failed: {}", WinSys::Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
	// one or the other
	else if (run && IsRunElevatedAtStartup())
		WinSys::LogonTask::Delete(ElevatedTaskName());
	UpdateStartupUI();
	return 0;
}

LRESULT CMainFrame::OnCheckUpdatesOption(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	settings.CheckForUpdates(!settings.CheckForUpdates());
	settings.Save();
	UISetCheck(ID_OPTIONS_CHECKUPDATES, settings.CheckForUpdates() != 0);
	return 0;
}

LRESULT CMainFrame::OnCheckUpdates(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	SetStatusText(0, L"Checking for updates...");
	UpdateChecker::CheckAsync(m_hWnd, true);
	return 0;
}

LRESULT CMainFrame::OnUpdateChecked(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<UpdateChecker::UpdateInfo> info(reinterpret_cast<UpdateChecker::UpdateInfo*>(lParam));
	if (info->Manual)
		SetStatusText(0, L"");
	if (!info->Ok) {
		// the daily check says nothing of a failure (offline...); it tries again next start
		if (info->Manual)
			AtlMessageBox(m_hWnd, std::format(L"Checking for updates failed: {}", info->Error).c_str(), IDR_MAINFRAME, MB_ICONWARNING);
		return 0;
	}
	auto& settings = AppSettings::Get();
	int64_t now;
	::GetSystemTimeAsFileTime((FILETIME*)&now);
	settings.LastUpdateCheck(std::to_wstring(now).c_str());
	settings.Save();
	if (!info->Newer) {
		if (info->Manual)
			AtlMessageBox(m_hWnd, std::format(L"You have the latest version of WinSysLive ({}).", info->Current).c_str(), IDR_MAINFRAME, MB_ICONINFORMATION);
		return 0;
	}
	// WinGet keeps its own record of the version: it updates what it installed
	bool winget = UpdateChecker::IsWingetInstall();
	if (!winget && !info->AssetUrl.empty()) {
		CUpdateDlg dlg(*info);
		if (dlg.DoModal(m_hWnd) == IDOK)
			InstallUpdate(dlg.GetFolder());
		return 0;
	}
	auto text = std::format(L"WinSysLive {} is available (you have {}).\n\n", info->Latest, info->Current);
	if (winget)
		text += L"It was installed with WinGet, so update it with:\n    winget upgrade ScorpioSoftware.WinSysLive\n\n";
	text += L"Open the release page?";
	if (AtlMessageBox(m_hWnd, text.c_str(), IDR_MAINFRAME, MB_YESNO | MB_ICONINFORMATION) == IDYES && !info->Url.empty())
		::ShellExecute(m_hWnd, L"open", info->Url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	return 0;
}

void CMainFrame::InstallUpdate(std::wstring const& folder) {
	std::wstring error;
	if (!UpdateInstaller::Install(folder, error)) {
		// empty: the UAC prompt was declined
		if (!error.empty())
			AtlMessageBox(m_hWnd, error.c_str(), IDR_MAINFRAME, MB_ICONERROR);
		return;
	}
	// the new exe, by the same path; /restart: it starts while this one still runs (Single Instance)
	SaveAllSettings();
	WCHAR exe[MAX_PATH];
	::GetModuleFileName(nullptr, exe, _countof(exe));
	if ((INT_PTR)::ShellExecute(nullptr, L"open", exe, L"/restart", nullptr, SW_SHOWNORMAL) > 32)
		PostMessage(WM_CLOSE);
	else
		AtlMessageBox(m_hWnd, L"The update is installed; it runs when WinSysLive starts again.", IDR_MAINFRAME, MB_ICONINFORMATION);
}

LRESULT CMainFrame::OnExportSettings(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// as they are now: the views' too
	SaveAllSettings();
	SuspendResumeHook sr;
	CSimpleFileDialog dlg(FALSE, L"ini", L"WinSysLive Settings.ini", OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER,
		L"Settings Files (*.ini)\0*.ini\0All Files (*.*)\0*.*\0", m_hWnd);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	std::wstring path = dlg.m_szFileName;
	if (!SettingsTransfer::Export(path)) {
		AtlMessageBox(m_hWnd, std::format(L"Failed to write {}: {}", path, WinSys::Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	SetStatusText(0, std::format(L"Settings exported to {}", path).c_str());
	return 0;
}

LRESULT CMainFrame::OnImportSettings(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	SuspendResumeHook sr;
	CSimpleFileDialog dlg(TRUE, L"ini", nullptr, OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER,
		L"Settings Files (*.ini)\0*.ini\0All Files (*.*)\0*.*\0", m_hWnd);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	std::wstring path = dlg.m_szFileName;
	if (!SettingsTransfer::StageImport(path)) {
		AtlMessageBox(m_hWnd, std::format(L"Failed to import {}: {}", path, WinSys::Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	// applied at the next start: the running app saves its own settings as it closes
	if (AtlMessageBox(m_hWnd, L"The settings are applied when WinSysLive starts again. Restart it now?", IDR_MAINFRAME,
		MB_YESNO | MB_ICONQUESTION) == IDYES) {
		WCHAR exe[MAX_PATH];
		::GetModuleFileName(nullptr, exe, _countof(exe));
		// /restart: it starts while this one still runs, so Single Instance doesn't apply to it
		if ((INT_PTR)::ShellExecute(nullptr, L"open", exe, L"/restart", nullptr, SW_SHOWNORMAL) > 32)
			PostMessage(WM_CLOSE);
	}
	else
		SetStatusText(0, L"The imported settings are applied when WinSysLive starts again");
	return 0;
}

bool CMainFrame::IsTaskManagerReplaced() {
	CRegKey key;
	if (key.Open(HKEY_LOCAL_MACHINE, TaskManagerOptionsKey, KEY_QUERY_VALUE) != ERROR_SUCCESS)
		return false;
	WCHAR value[MAX_PATH * 2];
	ULONG chars = _countof(value);
	if (key.QueryStringValue(L"Debugger", value, &chars) != ERROR_SUCCESS)
		return false;
	// another tool's (Process Explorer's) isn't this one
	return Lowercase(value).find(Lowercase(ExePath())) != std::wstring::npos;
}

std::wstring CMainFrame::TaskManagerTaskName() {
	// per user, as the task runs as its user: "WinSysLive Task Manager (user)"
	WCHAR user[256];
	DWORD size = _countof(user);
	if (!::GetUserName(user, &size))
		user[0] = 0;
	return std::format(L"WinSysLive Task Manager ({})", user);
}

bool CMainFrame::RegisterTaskManagerTask() {
	return WinSys::LogonTask::RegisterOnDemand(TaskManagerTaskName(), ExePath(), L"/taskmgr", true,
		L"Starts WinSysLive elevated when it replaces Task Manager (Options > Replace Task Manager), without a UAC prompt.");
}

LRESULT CMainFrame::OnReplaceTaskManager(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// Windows starts the "debugger" instead of taskmgr.exe (Ctrl+Shift+Esc too), with taskmgr's path as an argument
	bool replace = !IsTaskManagerReplaced();
	CRegKey key;
	auto error = key.Create(HKEY_LOCAL_MACHINE, TaskManagerOptionsKey, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE);
	if (error == ERROR_SUCCESS)
		error = replace ? key.SetStringValue(L"Debugger", std::format(L"\"{}\"", ExePath()).c_str()) : key.DeleteValue(L"Debugger");
	if (error != ERROR_SUCCESS)
		AtlMessageBox(m_hWnd, std::format(L"Failed to {} Task Manager: {}", replace ? L"replace" : L"restore",
			WinSys::Helpers::GetErrorText(error)).c_str(), IDR_MAINFRAME, MB_ICONERROR);
	else if (!replace)
		WinSys::LogonTask::Delete(TaskManagerTaskName());
	else if (!RegisterTaskManagerTask())
		AtlMessageBox(m_hWnd, std::format(L"Task Manager is replaced, but creating the task that starts WinSysLive elevated failed: {}\n\n"
			L"WinSysLive started as Task Manager asks for elevation instead.",
			WinSys::Helpers::GetErrorText(::GetLastError())).c_str(), IDR_MAINFRAME, MB_ICONWARNING);
	UISetCheck(ID_OPTIONS_REPLACETASKMANAGER, IsTaskManagerReplaced());
	return 0;
}

void CMainFrame::InitImageList() {
	auto size = DpiHelper::SmallIconSize(m_hWnd);
	m_Images.Create(size, size, ILC_COLOR32 | ILC_MASK, _countof(s_Icons) + 1, 16);
	AddImages();
}

void CMainFrame::AddImages() {
	auto size = DpiHelper::SmallIconSize(m_hWnd);
	for (auto id : s_Icons)
		m_IconIndices[id] = m_Images.AddIcon(IconHelper::LoadCached(id, size));
	// processes without an icon of their own get the system's default application icon
	CIcon hDefault(LoadDefaultProcessIcon(size));
	m_IconIndices[IDI_PROCESS] = m_Images.AddIcon(hDefault);
	// the system's stock icons (winuser.h's IDI_WARNING, IDI_ERROR...), by their IDs (above the app's), at this size; the
	// same number each time, as UpdateImageList expects the process icons at the same indices
	for (auto id : s_SystemIcons) {
		CIcon hIcon(IconHelper::Load(id, size));
		m_IconIndices[SystemIconId(id)] = hIcon ? m_Images.AddIcon(hIcon) : -1;
	}
}

void CMainFrame::UpdateImageList() {
	// the same image list (the views and the tab view have it) at the same indices, in the new size: SetIconSize
	// empties it, and the images are added again in their order, the process icons after the frame's
	auto size = DpiHelper::SmallIconSize(m_hWnd);
	m_Images.SetIconSize(size, size);
	AddImages();
	std::vector<std::pair<int, std::wstring const*>> processIcons;
	for (auto& [path, index] : m_ProcessIcons)
		if (index != GetIconIndex(IDI_PROCESS))
			processIcons.push_back({ index, &path });
	std::ranges::sort(processIcons);
	CIcon hDefault(LoadDefaultProcessIcon(size));
	for (auto& [index, path] : processIcons) {
		CIcon hIcon(ExtractFileIcon(*path, size));
		ATLVERIFY(m_Images.AddIcon(hIcon ? hIcon.m_hIcon : hDefault.m_hIcon) == index);
	}
}

void CMainFrame::InitToolBar(bool elevated) {
	CreateSimpleReBar(ATL_SIMPLE_REBAR_NOBORDER_STYLE);
	// the button images' size is at 96 DPI, scaled to the frame's
	m_ToolBar = ToolbarHelper::CreateAndInitToolBar(m_hWnd, s_ToolBarButtons, _countof(s_ToolBarButtons), ToolBarIconSize);
	AddToolBarImages();
	if (!elevated) {
		m_ToolBar.AddSeparator(0);
		m_ToolBar.AddButton(ID_FILE_RUNASADMIN, BTNS_BUTTON, TBSTATE_ENABLED, m_ShieldImage, nullptr, 0);
	}

	AddSimpleReBarBand(m_ToolBar);
	UIAddToolBar(m_ToolBar);
	m_WindowFinder.Init(m_ToolBar, ID_FIND_WINDOW,
		[this](HWND hWnd) { OnFinderHover(hWnd); }, [this](HWND hWnd) { OnWindowFound(hWnd); });
}

void CMainFrame::AddToolBarImages() {
	// after the buttons' own images
	auto size = DpiHelper::Scale(ToolBarIconSize, m_ToolBar.m_hWnd);
	CImageList images = m_ToolBar.GetImageList();
	// the pause button switches to a "run" image while paused
	m_PauseImage = 0;	// first button's image
	m_RunImage = images.AddIcon(IconHelper::LoadCached(IDI_RUN, size));
	CIcon hShield(IconHelper::GetStockIcon(SIID_SHIELD, true, DpiHelper::GetDpi(m_ToolBar)));
	m_ShieldImage = images.AddIcon(hShield);
}

void CMainFrame::UpdateToolBar() {
	// the buttons' images in the new size (the buttons keep their indices)
	ToolbarHelper::UpdateToolBarImages(m_ToolBar, s_ToolBarButtons, _countof(s_ToolBarButtons), ToolBarIconSize);
	AddToolBarImages();
	m_ToolBar.ChangeBitmap(ID_VIEW_PAUSE, m_Paused ? m_RunImage : m_PauseImage);
	m_ToolBar.AutoSize();
	// the band for the toolbar's new size, as AddSimpleReBarBand sets it: a button's height, the width to the last one's end
	CReBarCtrl rebar(m_hWndToolBar);
	for (UINT i = 0; i < rebar.GetBandCount(); i++) {
		REBARBANDINFO band{ sizeof(band), RBBIM_CHILD };
		if (rebar.GetBandInfo(i, &band) && band.hwndChild == m_ToolBar) {
			CRect rc;
			m_ToolBar.GetItemRect(m_ToolBar.GetButtonCount() - 1, &rc);
			band.fMask = RBBIM_CHILDSIZE | RBBIM_IDEALSIZE;
			band.cyMinChild = rc.Height();
			band.cxIdeal = rc.right;
			rebar.SetBandInfo(i, &band);
			break;
		}
	}
}

void CMainFrame::InitMenu(HMENU hMenu) {
	// GetShieldIcon creates a new icon on every call, and InitMenu caches its bitmaps by icon handle: one for each DPI
	static std::unordered_map<UINT, HICON> s_Shields;
	auto dpi = DpiHelper::GetDpi(m_hWnd);
	auto& hShield = s_Shields[dpi];
	if (!hShield)
		hShield = IconHelper::GetShieldIcon(dpi);

	std::vector<MenuItemData> commands{
		{ ID_FILE_RUNASADMIN, 0, hShield },
		{ ID_FILE_RUN, IDI_RUN_COMMAND },
		{ ID_FILE_RUNAS, IDI_USERS },
		{ ID_VIEW_PAUSE, IDI_PAUSE },
		{ ID_VIEW_REFRESH, IDI_REFRESH },
		// as in the process and thread context menus
		{ ID_PROCESS_KILL, IDI_DELETE },
		{ ID_PROCESS_SUSPEND, IDI_PAUSE },
		{ ID_PROCESS_RESUME, IDI_RUN },
		{ ID_SYSTEM_LOGONSESSIONS, IDI_LOGON_SESSIONS },
		{ ID_SYSTEM_SHARES, IDI_SHARE },
		{ ID_SYSTEM_NETWORKINFO, IDI_NETWORK },
		{ ID_SYSTEM_ETWSESSIONS, IDI_ETW },
		{ ID_SYSTEM_WINSTATIONS, IDI_WINSTA },
		{ ID_OPTIONS_ALERTS, IDI_ALERT },
		{ ID_OPTIONS_PROCESSRULES, IDI_CPU },
		{ ID_SYSTEM_POWERREQUESTS, IDI_CAPABILITY },
		{ ID_SYSTEM_PIPES, IDI_PIPE },
		{ ID_SYSTEM_PACKAGES, IDI_PACKAGE },
		{ ID_SYSTEM_FIREWALL, IDI_FIREWALL },
		{ ID_SYSTEM_COMREGISTRATION, IDI_COM },
		{ ID_SYSTEM_DCOM, IDI_COM_SERVER },
		{ ID_SYSTEM_VIRTUALMACHINES, IDI_VIRTUALMACHINE },
		{ ID_SYSTEM_RAM, IDI_MEMORY },
		{ ID_SYSTEM_KERNELCALLBACKS, IDI_SYSTEM_DRIVER },
		{ ID_SYSTEM_CERTIFICATES, IDI_CERTIFICATES },
		{ ID_SYSTEM_INFORMATION, IDI_SYSINFO },
		{ ID_FILE_SNAPSHOTS, IDI_SNAPSHOT },
		{ ID_EDIT_COPY, IDI_COPY },
		{ ID_OPTIONS_ALWAYSONTOP, IDI_PIN },
		{ ID_OPTIONS_PROCESSCOLORS, IDI_GRAPHICS },	// res\color_wheel.ico
		{ ID_NAV_BACK, IDI_BACK },
		{ ID_NAV_FORWARD, IDI_FORWARD },
	};
	for (auto& tab : s_Tabs)
		commands.push_back({ (int)tab.CommandId, (int)tab.Icon });

	WTLHelper::InitMenu(hMenu, commands.data(), (int)commands.size(), DpiHelper::SmallIconSize(m_hWnd));
}

void CMainFrame::RemoveRunAsAdminMenuItem() {
	CMenuHandle fileMenu = CMenuHandle(GetMenu()).GetSubMenu(0);
	for (int i = 0; i < fileMenu.GetMenuItemCount(); i++) {
		if (fileMenu.GetMenuItemID(i) == ID_FILE_RUNASADMIN) {
			fileMenu.DeleteMenu(i, MF_BYPOSITION);
			// and the separator that followed it
			if (i < fileMenu.GetMenuItemCount() && (fileMenu.GetMenuState(i, MF_BYPOSITION) & MF_SEPARATOR))
				fileMenu.DeleteMenu(i, MF_BYPOSITION);
			break;
		}
	}
}

void CMainFrame::InitStatusBar() {
	CreateSimpleStatusBar();
	m_StatusBar.SubclassWindow(m_hWndStatusBar);
	m_StatusBar.SetPanes(s_Panes, _countof(s_Panes), false);
	m_StatusBar.SetPaneText(ID_PANE_CPU, L"CPU: --");
	m_StatusBar.SetPaneText(ID_PANE_ELEVATION, WinSys::SecurityHelper::IsRunningElevated() ? L"Administrator" : L"Standard User");
	UpdatePausePane();
	UpdateSelectionPane(true);
}

void CMainFrame::UpdateSelectionPane(bool force) {
	if (!m_StatusBar)
		return;
	auto text = m_ActiveView ? m_ActiveView->GetSelectionText() : std::wstring();
	if (!force && text == m_SelectionText)
		return;
	m_SelectionText = std::move(text);
	m_StatusBar.SetPaneText(ID_PANE_SELECTION, m_SelectionText.c_str());
	m_StatusBar.SetPaneTipText(ID_PANE_SELECTION, m_SelectionText.c_str());
	// as wide as the text, but no more than a third of the bar: the first pane has the views' messages
	int width = 0;
	if (!m_SelectionText.empty()) {
		CClientDC dc(m_StatusBar);
		auto old = dc.SelectFont(m_StatusBar.GetFont());
		SIZE extent{};
		dc.GetTextExtent(m_SelectionText.c_str(), (int)m_SelectionText.size(), &extent);
		dc.SelectFont(old);
		CRect rc;
		m_StatusBar.GetClientRect(&rc);
		width = (std::min)((int)extent.cx + DpiHelper::Scale(12, m_hWnd), (std::max)(rc.Width() / 3, DpiHelper::Scale(100, m_hWnd)));
	}
	m_StatusBar.SetPaneWidth(ID_PANE_SELECTION, width);
}

void CMainFrame::UpdatePausePane() {
	if (!m_StatusBar)
		return;
	auto size = DpiHelper::SmallIconSize(m_hWnd);
	// the icons and the width only when the DPI changed (SetPanes, before this, set the width from the string again)
	bool resize = size != m_PaneIconSize;
	if (resize) {
		// the old icons are released after the pane takes the new one
		CIcon play(IconHelper::Load(IDI_RUN, size)), pause(IconHelper::Load(IDI_PAUSE, size));
		m_StatusBar.SetPaneIcon(ID_PANE_UPDATES, m_Paused ? pause : play);
		std::swap(m_PlayPaneIcon.m_hIcon, play.m_hIcon);
		std::swap(m_PausePaneIcon.m_hIcon, pause.m_hIcon);
		m_PaneIconSize = size;
	}
	m_StatusBar.SetPaneIcon(ID_PANE_UPDATES, m_Paused ? m_PausePaneIcon : m_PlayPaneIcon);
	m_StatusBar.SetPaneText(ID_PANE_UPDATES, m_Paused ? L"Paused" : L"Updating");
	auto interval = AppSettings::Get().UpdateInterval();
	m_StatusBar.SetPaneTipText(ID_PANE_UPDATES, m_Paused ? L"Updates are paused; click to resume"
		: std::format(L"Updating every {} s; click to pause", IntervalText::Seconds(interval)).c_str());
	if (!resize)
		return;
	// the icon, a gap and the longer text, in the status bar's font
	CClientDC dc(m_StatusBar);
	auto old = dc.SelectFont(m_StatusBar.GetFont());
	int text = 0;
	for (auto s : { L"Updating", L"Paused" }) {
		SIZE extent{};
		dc.GetTextExtent(s, -1, &extent);
		text = (std::max)(text, (int)extent.cx);
	}
	dc.SelectFont(old);
	m_StatusBar.SetPaneWidth(ID_PANE_UPDATES, size + text + DpiHelper::Scale(14, m_hWnd));
}

LRESULT CMainFrame::OnStatusBarClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	if (hdr->hwndFrom != m_hWndStatusBar) {
		bHandled = FALSE;
		return 0;
	}
	auto mouse = reinterpret_cast<NMMOUSE*>(hdr);
	// posted: pausing changes the parts, which the status bar is still handling the click with (it crashed)
	if ((int)mouse->dwItemSpec == m_StatusBar.GetPaneIndexFromID(ID_PANE_UPDATES))
		PostMessage(WM_COMMAND, ID_VIEW_PAUSE);
	return 0;
}

void CMainFrame::CreateTabs() {
	// the open tabs by their keys, in tab order; Processes is always there (first, if the setting lacks it)
	std::vector<TabType> types{ TabType::Processes };
	std::wstring keys = AppSettings::Get().Tabs();
	for (size_t start = 0; start <= keys.size(); ) {
		auto end = keys.find(L',', start);
		if (end == std::wstring::npos)
			end = keys.size();
		auto key = keys.substr(start, end - start);
		start = end + 1;
		auto tab = std::ranges::find_if(s_Tabs, [&](auto& t) { return key == t.Key; });
		if (tab == std::end(s_Tabs))
			continue;
		if (tab->Type == TabType::Processes)
			// where the setting has it
			std::erase(types, TabType::Processes);
		if (!std::ranges::contains(types, tab->Type))
			types.push_back(tab->Type);
	}
	if (!std::ranges::contains(types, TabType::Processes))
		types.insert(types.begin(), TabType::Processes);

	for (auto type : types)
		OpenTab(type);
	for (auto& v : m_Views)
		if (v.Type == TabType::Processes)
			m_Tabs.FixedPage = v.View->GetHwnd();
	int active = AppSettings::Get().ActiveTab();
	m_Tabs.SetActivePage(active >= 0 && active < m_Tabs.GetPageCount() ? active : 0);
	UpdateTabCommands();
	UpdateNavCommands();
}

CMainFrame::TabInfo const* CMainFrame::FindTab(TabType type) {
	auto tab = std::ranges::find(s_Tabs, type, &TabInfo::Type);
	return tab == std::end(s_Tabs) ? nullptr : &*tab;
}

CMainFrame::OpenView const* CMainFrame::GetPageView(int page) const {
	if (page < 0 || page >= m_Tabs.GetPageCount())
		return nullptr;
	auto hWnd = m_Tabs.GetPageHWND(page);
	auto it = std::ranges::find_if(m_Views, [&](auto& v) { return v.View->GetHwnd() == hWnd; });
	return it == m_Views.end() ? nullptr : &*it;
}

int CMainFrame::FindPage(TabType type) const {
	for (int i = 0; i < m_Tabs.GetPageCount(); i++)
		if (auto v = GetPageView(i); v && v->Type == type)
			return i;
	return -1;
}

IView* CMainFrame::OpenTab(TabType type, int page) {
	auto tab = FindTab(type);
	auto [view, map] = CreateView(type);
	ATLASSERT(view);
	// known before the page is added, which activates it (TBVN_PAGEACTIVATED)
	m_Views.push_back({ type, view });
	// a view opened later gets what the others got at startup (OnCreate)
	if (m_Started) {
		view->OnThemeChanged(WTLHelper::IsDarkMode());
		if (!m_Font.IsNull())
			view->OnFontChanged(m_Font);
	}
	int count = m_Tabs.GetPageCount();
	m_Tabs.InsertPage(page < 0 || page > count ? count : page, view->GetHwnd(), view->GetTitle(), GetIconIndex(tab->Icon), map);
	return view;
}

void CMainFrame::ForgetView(int page) {
	auto v = GetPageView(page);
	if (!v)
		return;
	auto view = v->View;
	if (v->Type != TabType::Processes)
		m_ClosedTabs.Push(v->Type, page);
	if (view == m_ActiveView) {
		view->OnActivate(false);
		m_ActiveView = nullptr;
	}
	std::erase_if(m_Views, [&](auto& open) { return open.View == view; });
}

void CMainFrame::CloseTab(int page) {
	auto v = GetPageView(page);
	if (!v || v->Type == TabType::Processes)
		return;
	ForgetView(page);
	// the tab view destroys the page's window, and the view deletes itself
	m_Tabs.RemovePage(page);
	UpdateTabCommands();
	SaveTabs();
}

LRESULT CMainFrame::OnTabClose(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	int page = (int)hdr->idFrom;
	auto v = GetPageView(page);
	if (!v || v->Type == TabType::Processes)
		return 1;
	ForgetView(page);
	// the tab view removes the page once this returns: the page without a view is left out of both
	UpdateTabCommands();
	SaveTabs();
	return 0;
}

void CMainFrame::UpdateTabCommands() {
	for (auto& tab : s_Tabs)
		UISetCheck(tab.CommandId, std::ranges::contains(m_Views, tab.Type, &OpenView::Type));
	auto active = GetPageView(m_Tabs.GetActivePage());
	UIEnable(ID_TAB_CLOSE, active && active->Type != TabType::Processes);
	UIEnable(ID_TAB_REOPEN, m_ClosedTabs.CanPop([&](TabType type) { return FindPage(type) >= 0; }));
}

void CMainFrame::SaveTabs() {
	std::wstring keys;
	for (int i = 0; i < m_Tabs.GetPageCount(); i++)
		if (auto v = GetPageView(i))
			keys += (keys.empty() ? L"" : L",") + std::wstring(FindTab(v->Type)->Key);
	auto& settings = AppSettings::Get();
	settings.Tabs(keys);
	settings.Save();
}

LRESULT CMainFrame::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	KillTimer(TimerId);
	if (m_HotKey)
		::UnregisterHotKey(m_hWnd, HotKeyId);
	SaveSettings();
	m_TrayIcons.RemoveAll();
	m_AlertIcon.Show(false);

	// the views delete themselves as their windows are destroyed, and the tab view activates pages while
	// removing them (TBVN_PAGEACTIVATED), so stop talking to the views now
	m_Views.clear();
	m_ActiveView = nullptr;

	// unregister message filtering and idle updates
	CMessageLoop* pLoop = _Module.GetMessageLoop();
	ATLASSERT(pLoop != NULL);
	pLoop->RemoveMessageFilter(this);
	pLoop->RemoveIdleHandler(this);

	bHandled = FALSE;
	return 1;
}

LRESULT CMainFrame::OnEndSession(UINT /*uMsg*/, WPARAM ending, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// logoff or shutdown: the process ends after this returns, without WM_DESTROY, so the views save now
	// what they'd save as they're destroyed
	if (ending) {
		KillTimer(TimerId);
		for (auto& v : m_Views)
			v.View->SaveSettings();
		SaveSettings();
	}
	return 0;
}

LRESULT CMainFrame::OnTimer(UINT /*uMsg*/, WPARAM id, LPARAM /*lParam*/, BOOL& bHandled) {
	if (id != TimerId) {
		bHandled = FALSE;
		return 0;
	}
	Refresh();
	return 0;
}

void CMainFrame::Refresh() {
	m_ProcessManager.Update();
	m_ProcessRules.Update(m_ProcessManager);
	RecordHistory();
	if (AppSettings::Get().LeakWatch())
		m_LeakWatcher.Update(m_ProcessManager);
	// the History recorder takes the changes and the trackers forget the exited processes before the views look
	Recorders::OnRefresh(m_ProcessManager);
	for (auto& v : m_Views)
		v.View->OnRefresh(v.View == m_ActiveView);
	// the CPU usage is the Idle process's, relative to the previous update: none on the first (UpdateStatusBar)
	bool cpuValid = m_CpuValid;
	UpdateStatusBar();
	std::optional<double> cpu;
	if (auto idle = m_ProcessManager.GetProcessById(0); idle && cpuValid)
		cpu = std::clamp(100.0 - idle->CPU / 10000.0, 0.0, 100.0);
	m_TrayIcons.Refresh(cpu);
	ShowAlerts(m_Alerts.Evaluate(m_ProcessManager, cpu, GetLeakWatcher()));
}

void CMainFrame::RecordHistory() {
	static const int processors = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
	static const int64_t frequency = [] { LARGE_INTEGER f; ::QueryPerformanceFrequency(&f); return f.QuadPart; }();
	LARGE_INTEGER now;
	::QueryPerformanceCounter(&now);
	// network bytes only while someone runs the tracker (it isn't started for this)
	auto network = NetworkTracking::Current();
	for (auto& p : m_ProcessManager.GetProcesses()) {
		auto info = p->NativeInfo;
		ProcessCounters counters;
		counters.Time = now.QuadPart;
		counters.KernelTime = info->KernelTime.QuadPart;
		counters.UserTime = info->UserTime.QuadPart;
		counters.Read = info->ReadTransferCount.QuadPart;
		counters.Write = info->WriteTransferCount.QuadPart;
		counters.Other = info->OtherTransferCount.QuadPart;
		counters.Private = (int64_t)info->PrivatePageCount;
		counters.WorkingSet = (int64_t)info->WorkingSetSize;
		if (network) {
			auto net = network->GetCounters(p->Id);
			counters.HasNetwork = true;
			counters.Received = net.Received;
			counters.Sent = net.Sent;
		}
		p->GetHistory().Push(counters, processors, frequency);
	}
}

void CMainFrame::UpdateStatusBar() {
	m_StatusBar.SetPaneText(ID_PANE_PROCESSES, std::format(L"Processes: {}", m_ProcessManager.GetProcessCount()).c_str());
	int64_t threads = 0;
	for (auto& p : m_ProcessManager.GetProcesses())
		threads += p->NativeInfo->NumberOfThreads;
	m_StatusBar.SetPaneText(ID_PANE_THREADS, (L"Threads: " + FormatHelper::FormatNumber(threads)).c_str());

	// the Idle process's CPU is computed relative to the previous update, so there's nothing to show after the first one
	if (!m_CpuValid) {
		m_CpuValid = true;
		return;
	}
	// ProcessInfo::CPU is in units of 1/10000 percent
	if (auto idle = m_ProcessManager.GetProcessById(0); idle) {
		auto cpu = std::clamp(100.0 - idle->CPU / 10000.0, 0.0, 100.0);
		m_StatusBar.SetPaneText(ID_PANE_CPU, std::format(L"CPU: {:.1f}%", cpu).c_str());
	}
}

void CMainFrame::SetUpdateInterval(int interval) {
	if (interval < IntervalText::MinMilliseconds || interval > IntervalText::MaxMilliseconds)
		interval = 1000;

	auto& settings = AppSettings::Get();
	settings.UpdateInterval(interval);
	// the views count the highlighting in updates
	Highlight::Set(settings.NewHighlight(), settings.ExitedHighlight(), interval);
	// one of the fixed intervals checked (their radio state: CheckMenuRadioItem when the menu opens), or Other with
	// the value in its text. Other can't have a radio range too, as WTL keeps an item's text and its range in one
	// union, so it's checked (a bullet all the same: its item is MFT_RADIOCHECK, which WTL keeps setting the text);
	// a range up to Other's number would also take in the priority commands' radio states, which lie between
	auto it = std::ranges::find(s_Intervals, interval, &IntervalInfo::Interval);
	bool other = it == std::end(s_Intervals);
	if (other)
		for (auto& i : s_Intervals)
			UISetRadio(i.CommandId, FALSE);
	else
		UISetRadioMenuItem(it->CommandId, ID_UPDATEINTERVAL_500, ID_UPDATEINTERVAL_5000);
	UISetCheck(ID_UPDATEINTERVAL_OTHER, other);
	UISetText(ID_UPDATEINTERVAL_OTHER, other ? std::format(L"&Other ({} s)...", IntervalText::Seconds(interval)).c_str() : L"&Other...");
	if (!m_Paused)
		SetTimer(TimerId, interval);
	// its tooltip says the interval
	UpdatePausePane();
}

void CMainFrame::SetPaused(bool paused) {
	m_Paused = paused;
	UISetCheck(ID_VIEW_PAUSE, paused);
	m_ToolBar.ChangeBitmap(ID_VIEW_PAUSE, paused ? m_RunImage : m_PauseImage);
	if (paused)
		KillTimer(TimerId);
	else
		SetTimer(TimerId, AppSettings::Get().UpdateInterval());
	m_StatusBar.SetPaneText(ID_DEFAULT_PANE, paused ? L"Updates paused" : L"Ready");
	UpdatePausePane();
}

void CMainFrame::SaveSettings() {
	auto& settings = AppSettings::Get();
	settings.SaveWindowPosition(m_hWnd, AppSettings::MainWindowPlacement);
	settings.ActiveTab(m_Tabs.GetActivePage());
	settings.Save();
	// dragging may have reordered them
	SaveTabs();
}

LRESULT CMainFrame::OnPageActivated(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	// by the view, not the index: removing a page and dragging tabs shift the indices
	auto v = GetPageView(static_cast<int>(hdr->idFrom));
	auto view = v ? v->View : nullptr;
	if (view == m_ActiveView)
		return 0;
	if (m_ActiveView)
		m_ActiveView->OnActivate(false);
	m_ActiveView = view;
	if (view)
		view->OnActivate(true);
	// Close Tab: not for Processes
	UpdateTabCommands();
	return 0;
}

LRESULT CMainFrame::OnRun(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CRunDlg dlg(RunType::Default);
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnRunLimited(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CRunDlg dlg(RunType::Limited);
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnRunAsSystem(WORD, WORD, HWND, BOOL&) {
	CRunDlg dlg(RunType::System);
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnRunAs(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CRunAsDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnFileExit(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	PostMessage(WM_CLOSE);
	return 0;
}

LRESULT CMainFrame::OnRunAsAdmin(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// save first, so the elevated instance starts with the current settings; /restart: it starts while this one
	// still runs, so Single Instance doesn't apply to it
	SaveSettings();
	if (WinSys::SecurityHelper::RunElevated(L"/restart"))
		PostMessage(WM_CLOSE);
	return 0;
}

LRESULT CMainFrame::OnViewStatusBar(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool show = !::IsWindowVisible(m_hWndStatusBar);
	ShowStatusBar(show);
	auto& settings = AppSettings::Get();
	settings.StatusBar(show);
	settings.Save();
	return 0;
}

LRESULT CMainFrame::OnViewToolBar(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool show = !::IsWindowVisible(m_hWndToolBar);
	ShowToolBar(show);
	auto& settings = AppSettings::Get();
	settings.ToolBar(show);
	settings.Save();
	return 0;
}

void CMainFrame::ShowStatusBar(bool show) {
	::ShowWindow(m_hWndStatusBar, show ? SW_SHOWNOACTIVATE : SW_HIDE);
	UISetCheck(ID_VIEW_STATUS_BAR, show);
	UpdateLayout();
}

void CMainFrame::ShowToolBar(bool show) {
	// m_hWndToolBar is the rebar hosting the toolbar
	::ShowWindow(m_hWndToolBar, show ? SW_SHOWNOACTIVATE : SW_HIDE);
	UISetCheck(ID_VIEW_TOOLBAR, show);
	UpdateLayout();
}

LRESULT CMainFrame::OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Refresh();
	return 0;
}

LRESULT CMainFrame::OnPause(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	SetPaused(!m_Paused);
	return 0;
}

LRESULT CMainFrame::OnUpdateInterval(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto it = std::ranges::find(s_Intervals, id, &IntervalInfo::CommandId);
	ATLASSERT(it != std::end(s_Intervals));
	SetUpdateInterval(it->Interval);
	return 0;
}

LRESULT CMainFrame::OnOtherUpdateInterval(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CUpdateIntervalDlg dlg(AppSettings::Get().UpdateInterval());
	if (dlg.DoModal(m_hWnd) == IDOK)
		SetUpdateInterval(dlg.GetInterval());
	return 0;
}

bool CMainFrame::SetGlobalHotKey(WORD hotKey) {
	if (hotKey == m_HotKey)
		return true;
	if (m_HotKey)
		::UnregisterHotKey(m_hWnd, HotKeyId);
	if (hotKey && !::RegisterHotKey(m_hWnd, HotKeyId, GlobalHotKey::Modifiers(hotKey), GlobalHotKey::VirtualKey(hotKey))) {
		auto error = ::GetLastError();
		// the old one back
		if (m_HotKey && !::RegisterHotKey(m_hWnd, HotKeyId, GlobalHotKey::Modifiers(m_HotKey), GlobalHotKey::VirtualKey(m_HotKey)))
			m_HotKey = 0;
		::SetLastError(error);
		return false;
	}
	m_HotKey = hotKey;
	return true;
}

LRESULT CMainFrame::OnGlobalHotKey(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	CHotKeyDlg dlg((WORD)settings.GlobalHotKey(), [this](WORD key) { return SetGlobalHotKey(key); });
	if (dlg.DoModal(m_hWnd) == IDOK) {
		settings.GlobalHotKey(dlg.GetHotKey());
		settings.Save();
	}
	return 0;
}

LRESULT CMainFrame::OnHotKey(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled) {
	if (wParam != HotKeyId) {
		bHandled = FALSE;
		return 0;
	}
	// in front already: minimized (to the tray, with Minimize to Tray); else shown, in front
	if (::GetForegroundWindow() == m_hWnd && IsWindowVisible() && !IsIconic())
		ShowWindow(SW_MINIMIZE);
	else {
		RestoreWindow();
		// a modal dialog of the frame's comes to the front with it
		if (auto popup = ::GetLastActivePopup(m_hWnd); popup != m_hWnd)
			::SetForegroundWindow(popup);
	}
	return 0;
}

LRESULT CMainFrame::OnCloseTab(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CloseTab(m_Tabs.GetActivePage());
	return 0;
}

LRESULT CMainFrame::OnReopenTab(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// a tab opened again since (from the Details menu, Go to...) is passed over
	ClosedTabs<TabType>::Entry entry;
	if (!m_ClosedTabs.Pop([&](TabType type) { return FindPage(type) >= 0; }, entry))
		return 0;
	OpenTab(entry.Tab, entry.Page);
	UpdateTabCommands();
	SaveTabs();
	return 0;
}

LRESULT CMainFrame::OnViewTab(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// a closed tab opens; an open one becomes active, and the active one closes (except Processes)
	auto tab = std::ranges::find(s_Tabs, (UINT)id, &TabInfo::CommandId);
	if (tab == std::end(s_Tabs))
		return 0;
	int page = FindPage(tab->Type);
	if (page < 0) {
		OpenTab(tab->Type);
		UpdateTabCommands();
		SaveTabs();
	}
	else if (page != m_Tabs.GetActivePage())
		m_Tabs.SetActivePage(page);
	else
		CloseTab(page);
	return 0;
}

LRESULT CMainFrame::OnAppAbout(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CAboutDlg dlg;
	dlg.DoModal();
	return 0;
}

LRESULT CMainFrame::OnTheme(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	settings.FollowWindowsTheme(id == ID_THEME_SYSTEM);
	if (id != ID_THEME_SYSTEM)
		settings.DarkMode(id == ID_THEME_DARK);
	settings.Save();
	UpdateThemeChecks();
	if (bool dark = WantsDarkMode(); dark != WTLHelper::IsDarkMode())
		SetDarkMode(dark);
	return 0;
}

LRESULT CMainFrame::OnSettingChange(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	bHandled = FALSE;
	// Windows' light or dark mode changed (Settings > Personalization > Colors)
	if (lParam && ::_wcsicmp((PCWSTR)lParam, L"ImmersiveColorSet") == 0 && AppSettings::Get().FollowWindowsTheme())
		if (bool dark = WantsDarkMode(); dark != WTLHelper::IsDarkMode())
			SetDarkMode(dark);
	return 0;
}

bool CMainFrame::WantsDarkMode() {
	auto& settings = AppSettings::Get();
	return settings.FollowWindowsTheme() ? WTLHelper::IsSystemInDarkMode() : settings.DarkMode() != 0;
}

void CMainFrame::UpdateThemeChecks() {
	auto& settings = AppSettings::Get();
	bool follow = settings.FollowWindowsTheme(), dark = settings.DarkMode();
	UISetCheck(ID_THEME_LIGHT, !follow && !dark);
	UISetCheck(ID_THEME_DARK, !follow && dark);
	UISetCheck(ID_THEME_SYSTEM, follow);
}

LRESULT CMainFrame::OnFont(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the setting's height is at 96 DPI; the dialog takes it at the screen's DPI, and the current font if there's no setting
	CClientDC dc(m_hWnd);
	int dpi = dc.GetDeviceCaps(LOGPIXELSY);
	LOGFONT lf;
	m_Font.IsNull() ? (void)::SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof(lf), &lf, 0, dpi) : (void)m_Font.GetLogFont(&lf);
	if (!m_Font.IsNull())
		lf.lfHeight = ::MulDiv(lf.lfHeight, dpi, ::GetDpiForWindow(m_hWnd));

	CFontDialog dlg(&lf, CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;

	lf = dlg.m_lf;
	lf.lfHeight = ::MulDiv(lf.lfHeight, 96, dpi);
	lf.lfWidth = 0;
	auto& settings = AppSettings::Get();
	settings.Font(lf);
	settings.Save();
	ApplyFont();
	UIEnable(ID_OPTIONS_DEFAULTFONT, true);
	return 0;
}

LRESULT CMainFrame::OnDefaultFont(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	settings.Font(LOGFONT{});
	settings.Save();
	ApplyFont();
	UIEnable(ID_OPTIONS_DEFAULTFONT, false);
	return 0;
}

LRESULT CMainFrame::OnProcessColors(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CProcessColorsDlg dlg(ProcessColors::Load());
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	ProcessColors::Save(dlg.GetEntries());
	for (auto& v : m_Views)
		v.View->OnProcessColorsChanged();
	return 0;
}

LRESULT CMainFrame::OnResolveSymbols(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	bool resolve = !settings.ResolveSymbols();
	settings.ResolveSymbols(resolve);
	settings.Save();
	// the engine is shared with the property sheets' threads, whose lists show the change on their next refresh
	SymbolEngine::Get().Enable(resolve);
	UISetCheck(id, resolve);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
	return 0;
}

LRESULT CMainFrame::OnHighlighting(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	CHighlightDlg dlg(settings.NewHighlight(), settings.ExitedHighlight(), settings.UpdateInterval());
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	settings.NewHighlight(dlg.GetNewSeconds());
	settings.ExitedHighlight(dlg.GetExitedSeconds());
	settings.Save();
	Highlight::Set(dlg.GetNewSeconds(), dlg.GetExitedSeconds(), settings.UpdateInterval());
	return 0;
}

LRESULT CMainFrame::OnVirusTotal(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	CVirusTotalDlg dlg(VirusTotalChecker::Unprotect(settings.VirusTotalKey()), settings.VirusTotalRate());
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	auto stored = VirusTotalChecker::Protect(dlg.GetKey());
	if (!dlg.GetKey().empty() && stored.empty()) {
		AtlMessageBox(m_hWnd, L"The API key couldn't be encrypted, so it wasn't saved.", IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	settings.VirusTotalKey(stored);
	settings.VirusTotalRate(dlg.GetRate());
	settings.Save();
	VirusTotalChecker::Get().SetRequestsPerMinute(dlg.GetRate());
	VirusTotalChecker::Get().SetApiKey(dlg.GetKey());
	return 0;
}

LRESULT CMainFrame::OnFirmware(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CFirmwareDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnMemoryListCommand(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	using WinSys::MemoryListCommand;
	static const struct {
		UINT Id;
		MemoryListCommand Command;
		PCWSTR Name, Effect;
	} commands[] = {
		{ ID_MEMORY_EMPTYWORKINGSETS, MemoryListCommand::EmptyWorkingSets, L"Empty Working Sets",
			L"Every process's working set is trimmed: its pages move to the standby and modified lists, and the processes fault them back in as they use them, which slows them down for a while." },
		{ ID_MEMORY_FLUSHMODIFIED, MemoryListCommand::FlushModifiedList, L"Flush Modified List",
			L"The modified pages are written to their files and page files, and become standby pages." },
		{ ID_MEMORY_PURGESTANDBY, MemoryListCommand::PurgeStandbyList, L"Purge Standby List",
			L"The standby pages are freed: the cached file data and the pages trimmed from working sets have to be read from disk again when they're needed." },
		{ ID_MEMORY_PURGELOWSTANDBY, MemoryListCommand::PurgeLowPriorityStandbyList, L"Purge Low-Priority Standby List",
			L"The standby pages of priority 0 (mostly prefetched and background data) are freed." },
	};
	auto it = std::ranges::find(commands, (UINT)id, &std::remove_extent_t<decltype(commands)>::Id);
	if (it == std::end(commands))
		return 0;
	if (AtlMessageBox(m_hWnd, std::format(L"{}\n\n{}", it->Effect, L"Go ahead?").c_str(), it->Name, MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
		return 0;

	// what it changed, from the lists before and after
	auto before = WinSys::MemoryLists::Read();
	bool done;
	{
		CWaitCursor wait;
		done = WinSys::MemoryLists::Execute(it->Command);
	}
	if (!done) {
		auto error = ::GetLastError();
		AtlMessageBox(m_hWnd, (error == ERROR_PRIVILEGE_NOT_HELD ? std::wstring(L"This needs administrator rights (File > Run as Administrator).")
			: std::format(L"Failed: {}", WinSys::Helpers::GetErrorText(error))).c_str(), it->Name, MB_ICONERROR);
		return 0;
	}
	auto after = WinSys::MemoryLists::Read();
	std::wstring text = std::format(L"{}: done", it->Name);
	if (before && after) {
		// FormatBytes leaves zero empty
		auto size = [](uint64_t bytes) { return bytes ? FormatHelper::FormatBytes(bytes) : std::wstring(L"0 B"); };
		text += std::format(L"; free {} -> {}, standby {} -> {}, modified {} -> {}",
			size(before->Free + before->Zeroed), size(after->Free + after->Zeroed), size(before->Standby()), size(after->Standby()),
			size(before->Modified), size(after->Modified));
	}
	SetStatusText(0, text.c_str());
	return 0;
}

LRESULT CMainFrame::OnComputerCommand(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	using namespace WinSys;
	static const struct {
		UINT Id;
		PCWSTR Name;
		PCWSTR Question;	// nullptr: no confirmation (nothing is closed)
		bool(*Action)();
	} commands[] = {
		{ ID_COMPUTER_LOCK, L"Lock", nullptr, [] { return Power::Lock(); } },
		{ ID_COMPUTER_LOGOFF, L"Log Off", L"Log off? Programs that are open will be closed.", [] { return Power::LogOff(); } },
		{ ID_COMPUTER_SLEEP, L"Sleep", nullptr, [] { return Power::Sleep(); } },
		{ ID_COMPUTER_HIBERNATE, L"Hibernate", nullptr, [] { return Power::Hibernate(); } },
		{ ID_COMPUTER_RESTART, L"Restart", L"Restart the computer? Programs that are open will be closed.", [] { return Power::Restart(); } },
		{ ID_COMPUTER_SHUTDOWN, L"Shut Down", L"Shut down the computer? Programs that are open will be closed.", [] { return Power::Shutdown(); } },
		{ ID_COMPUTER_BOOTOPTIONS, L"Restart to Boot Options",
			L"Restart the computer into the boot options (advanced startup)? Programs that are open will be closed.",
			[] { return Power::RestartToBootOptions(); } },
		{ ID_COMPUTER_FIRMWARE, L"Restart to Firmware",
			L"Restart the computer into the firmware's setup (UEFI)? Programs that are open will be closed.",
			[] { return Power::RestartToFirmware(); } },
	};
	auto it = std::ranges::find(commands, (UINT)id, &std::remove_extent_t<decltype(commands)>::Id);
	if (it == std::end(commands))
		return 0;
	if (it->Question && AtlMessageBox(m_hWnd, it->Question, it->Name, MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK)
		return 0;
	// the settings are saved when the session ends (WM_ENDSESSION)
	if (!it->Action()) {
		auto error = ::GetLastError();
		AtlMessageBox(m_hWnd, std::format(L"{} failed: {}", it->Name, WinSys::Helpers::GetErrorText(error)).c_str(), it->Name, MB_ICONERROR);
	}
	return 0;
}

LRESULT CMainFrame::OnPipes(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CPipesDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnComRegistration(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CComRegistrationDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnDcom(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CDcomDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnVirtualMachines(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CVirtualMachinesDlg dlg(m_ProcessManager, [this](uint32_t pid) { GoToProcess(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnFirewall(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the processes by image path (lowercase), from the current snapshot (on this thread, which owns it)
	CFirewallDlg dlg([this] {
		std::unordered_map<std::wstring, std::vector<uint32_t>> running;
		for (auto& p : m_ProcessManager.GetProcesses()) {
			auto path = p->GetImagePath();
			if (path.empty())
				continue;
			::CharLowerBuff(path.data(), (DWORD)path.size());
			running[path].push_back(p->Id);
		}
		return running;
		}, [this](uint32_t pid) { GoToProcess(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnPackages(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the packaged processes, by package full name, from the current snapshot (on this thread, which owns it)
	CPackagesDlg dlg([this] {
		std::unordered_map<std::wstring, std::vector<uint32_t>> running;
		for (auto& p : m_ProcessManager.GetProcesses())
			if (auto& name = p->GetPackageName(); !name.empty())
				running[name].push_back(p->Id);
		return running;
		}, [this](uint32_t pid) { GoToProcess(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnInstallService(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CServiceInstallDlg dlg(false, L"Install Driver or Service");
	if (dlg.DoModal(m_hWnd) == IDOK)
		// the Services and Drivers tabs show it with their next refresh
		SetStatusText(0, std::format(L"{} {} created", dlg.IsDriver() ? L"Driver" : L"Service", dlg.GetName()).c_str());
	return 0;
}

LRESULT CMainFrame::OnCommandPalette(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the main menu's commands, in menu order, with the menus they're in; the disabled ones left out
	std::vector<CCommandPaletteDlg::Command> commands;
	auto collect = [&](auto& self, HMENU hMenu, std::wstring const& path) -> void {
		for (int i = 0, count = ::GetMenuItemCount(hMenu); i < count; i++) {
			WCHAR text[256]{};
			MENUITEMINFO info{ sizeof(info), MIIM_FTYPE | MIIM_ID | MIIM_STATE | MIIM_SUBMENU | MIIM_STRING };
			info.dwTypeData = text;
			info.cch = _countof(text);
			if (!::GetMenuItemInfo(hMenu, i, TRUE, &info) || (info.fType & MFT_SEPARATOR))
				continue;
			// "&Name\tShortcut"
			std::wstring item(text), shortcut;
			if (auto tab = item.find(L'\t'); tab != std::wstring::npos) {
				shortcut = item.substr(tab + 1);
				item.resize(tab);
			}
			std::erase(item, L'&');
			if (info.hSubMenu) {
				self(self, info.hSubMenu, path.empty() ? item : path + L" > " + item);
				continue;
			}
			if (info.wID == 0 || info.wID == ID_VIEW_COMMANDPALETTE)
				continue;
			auto state = UIGetState(info.wID);
			if ((state & UPDUI_DISABLED) || (info.fState & MFS_DISABLED))
				continue;
			int image = -1;
			for (auto& t : s_Tabs)
				if (t.CommandId == info.wID)
					image = GetIconIndex(t.Icon);
			commands.push_back({ info.wID, item, path, shortcut, image, (state & UPDUI_CHECKED) || (info.fState & MFS_CHECKED) });
		}
	};
	collect(collect, GetMenu(), L"");

	// the commands run last from it, newest first
	auto& settings = AppSettings::Get();
	std::vector<UINT> recent;
	std::wstring list = settings.CommandPaletteRecent();
	for (size_t start = 0; start < list.size(); ) {
		auto comma = list.find(L',', start);
		if (auto id = (UINT)std::wcstoul(list.substr(start, comma - start).c_str(), nullptr, 10))
			recent.push_back(id);
		if (comma == std::wstring::npos)
			break;
		start = comma + 1;
	}

	CCommandPaletteDlg dlg(std::move(commands), m_Images, recent);
	// View > Search (Ctrl+Shift+Q): the same, without the commands
	if (wID == ID_VIEW_SEARCH)
		dlg.SetSearchOnly();
	// the search: the processes from the snapshot now; the services, the loaded drivers and the devices read on the
	// palette's thread (WinSys only there: the icons' indices are looked up here)
	std::vector<CCommandPaletteDlg::SearchItem> processes;
	for (auto& p : m_ProcessManager.GetProcesses()) {
		if (p->Id == 0)
			continue;
		auto pid = p->Id;
		processes.push_back({ p->GetImageName(), L"Process", std::format(L"PID {}", pid), GetProcessIcon(*p),
			[this, pid] { GoToProcess(pid); } });
	}
	// the open tabs' own rows (the Events tab's events): choosing one activates its tab, which selects it
	for (int page = 0; page < m_Tabs.GetPageCount(); page++) {
		auto open = GetPageView(page);
		if (!open || !open->View)
			continue;
		std::vector<SearchEntry> entries;
		open->View->GetSearchEntries(entries);
		auto type = open->Type;
		for (auto& e : entries)
			processes.push_back({ e.Name, e.Kind, e.Detail, e.Image, [this, type, key = e.Key] {
				Jump([&] {
					if (auto view = ActivateTab(type); view && !view->ShowSearchEntry(key))
						AtlMessageBox(m_hWnd, L"It isn't there anymore.", IDR_MAINFRAME, MB_ICONINFORMATION);
					});
				} });
	}
	// the processes' names, for the connections the loader reads
	std::unordered_map<uint32_t, std::wstring> names;
	for (auto& p : m_ProcessManager.GetProcesses())
		names[p->Id] = p->GetImageName();
	auto tabIcon = [&](TabType type) {
		auto tab = std::ranges::find(s_Tabs, type, &TabInfo::Type);
		return tab == std::end(s_Tabs) ? -1 : GetIconIndex(tab->Icon);
	};
	int serviceIcon = tabIcon(TabType::Services), driverIcon = tabIcon(TabType::KernelModules), deviceIcon = tabIcon(TabType::Devices);
	int connectionIcon = tabIcon(TabType::Network);
	dlg.SetSearch(std::move(processes), [this, serviceIcon, driverIcon, deviceIcon, connectionIcon, names = std::move(names)] {
		std::vector<CCommandPaletteDlg::SearchItem> items;
		for (auto& s : WinSys::ServiceManager::EnumServices(WinSys::ServiceEnumType::AllServices)) {
			auto name = s.GetName();
			items.push_back({ s.GetDisplayName(), L"Service", name, serviceIcon, [this, name] { GoToService(name); } });
		}
		for (auto& m : WinSys::KernelModules::Enum()) {
			auto path = m.Path;
			items.push_back({ m.Name, L"Driver", path, driverIcon, [this, path] { GoToKernelModule(path); } });
		}
		// the connections, by their remote end (a listener's: its local one): going to the process that owns it
		if (auto connections = WinSys::ConnectionInfo::Read())
			for (auto& c : *connections) {
				bool v6 = c.Id.Proto == WinSys::ConnectionProtocol::Tcp6 || c.Id.Proto == WinSys::ConnectionProtocol::Udp6;
				auto endpoint = [&](std::wstring const& address, uint16_t port) {
					return v6 ? std::format(L"[{}]:{}", address, port) : std::format(L"{}:{}", address, port);
				};
				bool remote = !c.RemoteText.empty() && c.Id.RemotePort;
				auto pid = c.Id.Pid;
				auto name = names.contains(pid) ? names.at(pid) : std::wstring(L"?");
				std::wstring state = WinSys::ConnectionInfo::StateName(c);
				items.push_back({ remote ? endpoint(c.RemoteText, c.Id.RemotePort) : endpoint(c.LocalText, c.Id.LocalPort), L"Connection",
					// the process first: the palette's last column is narrow
					std::format(L"{} ({}), {}{}{}{}", name, pid, WinSys::ConnectionInfo::ProtocolName(c.Id.Proto), state.empty() ? L"" : L" ", state,
						remote ? L", local " + endpoint(c.LocalText, c.Id.LocalPort) : L""),
					connectionIcon, [this, pid] { GoToProcess(pid); } });
			}
		if (auto devices = WinSys::Devices::Enum(false))
			for (auto& d : *devices) {
				if (d.Depth == 0 || d.Name.empty())
					continue;
				items.push_back({ d.Name, L"Device", d.ClassName, deviceIcon, [this, d] { ShowDevice(d); } });
			}
		return items;
		});
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	if (auto& go = dlg.GetSearchAction()) {
		go();
		return 0;
	}
	auto id = dlg.GetCommand();
	std::erase(recent, id);
	recent.insert(recent.begin(), id);
	if (recent.size() > 8)
		recent.resize(8);
	list.clear();
	for (auto r : recent)
		list += (list.empty() ? L"" : L",") + std::to_wstring(r);
	settings.CommandPaletteRecent(list);
	settings.Save();
	// as if from the menu: the frame routes a view's commands to the active view
	PostMessage(WM_COMMAND, MAKEWPARAM(id, 0));
	return 0;
}

LRESULT CMainFrame::OnPowerRequests(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CPowerRequestsDlg dlg([this](uint32_t pid) { GoToProcess(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnWindowStations(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CWindowStationsDlg dlg(m_Images, [this](UINT id) { return GetIconIndex(id); },
		[this](uint32_t pid) { return m_ProcessManager.GetProcessNameById(pid); }, [this](uint32_t pid) { GoToProcess(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnEtwSessions(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CEtwSessionsDlg dlg([this](uint32_t pid) { return m_ProcessManager.GetProcessNameById(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnSearchEngine(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	SearchOnline::SetEngine((SearchOnline::Engine)(wID - ID_SEARCHENGINE_GOOGLE));
	UpdateSearchEngineChecks();
	return 0;
}

void CMainFrame::UpdateSearchEngineChecks() {
	auto engine = (UINT)SearchOnline::GetEngine();
	for (UINT id = ID_SEARCHENGINE_GOOGLE; id <= ID_SEARCHENGINE_DUCKDUCKGO; id++)
		UISetCheck(id, id - ID_SEARCHENGINE_GOOGLE == engine);
}

LRESULT CMainFrame::OnCertificates(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CCertificatesDlg dlg(m_Images, [this](UINT id) { return GetIconIndex(id); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnKernelCallbacks(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CKernelCallbacksDlg dlg;
	// Go to Driver closes the dialog first: the Kernel Modules tab is behind it
	if (dlg.DoModal(m_hWnd) == IDC_KC_GOTO)
		GoToKernelModule(dlg.GetDriverPath());
	return 0;
}

LRESULT CMainFrame::OnNetworkInfo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CNetworkInfoDlg dlg([this](uint32_t pid) { return m_ProcessManager.GetProcessNameById(pid); },
		[this](uint32_t pid) { GoToProcess(pid); });
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnShares(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CNetworkSharesDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnRam(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CRamDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnPageFiles(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CPageFilesDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnSystemInformation(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CSystemInfoDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnSnapshots(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CSnapshotDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnLogonSessions(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CLogonSessionsDlg dlg;
	dlg.DoModal(m_hWnd);
	return 0;
}

LRESULT CMainFrame::OnSymbolSettings(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CSymbolSettingsDlg dlg;
	if (dlg.DoModal(m_hWnd) == IDOK) {
		// the engine resolves again what's shown (the property sheets' lists on their next refresh)
		SymbolEngine::Get().SetSearchPath(BuildSymbolSearchPath(CSymbolSettingsDlg::LoadOptions()));
		RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
	}
	return 0;
}

HWND CMainFrame::GetExportList() {
	auto view = m_ActiveView;
	if (!view)
		return nullptr;
	auto focus = ::GetFocus();
	WCHAR className[32];
	if (focus && ::IsChild(view->GetHwnd(), focus) && ::GetClassName(focus, className, _countof(className))
		&& ::_wcsicmp(className, WC_LISTVIEW) == 0)
		return focus;
	return view->GetExportList();
}

std::vector<std::vector<std::wstring>> CMainFrame::GetExportRows(HWND hList) {
	auto view = m_ActiveView;
	// a TreeListView's tree column comes from the view
	if (view->GetTreeColumnText(hList, 0))
		return ListExport::GetRows(hList, [&](int row) { return view->GetTreeColumnText(hList, row).value_or(L""); });
	return ListExport::GetRows(hList);
}

LRESULT CMainFrame::OnExportList(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto hList = GetExportList();
	if (!hList)
		return 0;
	// read before the dialog: the list goes on changing while it's open
	auto rows = GetExportRows(hList);
	CString title = m_ActiveView->GetTitle();
	SuspendResumeHook sr;
	CSimpleFileDialog dlg(FALSE, L"csv", title + L".csv", OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER,
		L"CSV Files (*.csv)\0*.csv\0Text Files, Tab Separated (*.txt)\0*.txt\0", m_hWnd);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	std::wstring path = dlg.m_szFileName;
	bool tabs = dlg.m_ofn.nFilterIndex == 2;
	if (!ListExport::Save(path, tabs ? ListExport::ToText(rows) : ListExport::ToCsv(rows))) {
		AtlMessageBox(m_hWnd, std::format(L"Failed to write {}: {}", path, WinSys::Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	SetStatusText(0, std::format(L"{} rows exported to {}", rows.size() - 1, path).c_str());
	return 0;
}

LRESULT CMainFrame::OnCopyAllRows(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto hList = GetExportList()) {
		auto rows = GetExportRows(hList);
		ClipboardHelper::CopyText(m_hWnd, ListExport::ToText(rows).c_str());
		SetStatusText(0, std::format(L"{} rows copied", rows.size() - 1).c_str());
	}
	return 0;
}

CFindHandleDlg& CMainFrame::ShowFindDialog() {
	if (!m_FindDlg || !m_FindDlg->IsWindow()) {
		m_FindDlg = std::make_unique<CFindHandleDlg>(this);
		m_FindDlg->Create(m_hWnd);
	}
	m_FindDlg->ShowWindow(SW_SHOW);
	m_FindDlg->SetActiveWindow();
	return *m_FindDlg;
}

LRESULT CMainFrame::OnFindHandle(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& dlg = ShowFindDialog();
	dlg.GotoDlgCtrl(dlg.GetDlgItem(IDC_FIND_TEXT));
	return 0;
}

void CMainFrame::ShowLocks(std::wstring const& path) {
	ShowFindDialog().FindLocks(path);
}

LRESULT CMainFrame::OnFindLocks(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// a file; a folder is typed in the dialog, dropped on the window, or chosen from Explorer's menu
	SuspendResumeHook sr;
	CShellFileOpenDialog dlg(nullptr, FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	CString path;
	if (SUCCEEDED(dlg.GetFilePath(path)))
		ShowLocks((PCWSTR)path);
	return 0;
}

LRESULT CMainFrame::OnExplorerLocks(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool on = !ExplorerMenu::IsRegistered();
	if (!(on ? ExplorerMenu::Register() : ExplorerMenu::Unregister()))
		AtlMessageBox(m_hWnd, std::format(L"Failed to change Explorer's menu: {}", WinSys::Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
	UISetCheck(ID_OPTIONS_EXPLORERLOCKS, ExplorerMenu::IsRegistered());
	return 0;
}

LRESULT CMainFrame::OnCopyData(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	auto cds = reinterpret_cast<COPYDATASTRUCT const*>(lParam);
	if (!cds || cds->dwData != ExplorerMenu::CopyDataLocks || cds->cbData < sizeof(WCHAR) * 2 || cds->cbData % sizeof(WCHAR)) {
		bHandled = FALSE;
		return FALSE;
	}
	// the data needn't end with a null: the length is the size
	std::wstring path(static_cast<PCWSTR>(cds->lpData), cds->cbData / sizeof(WCHAR));
	if (auto end = path.find(L'\0'); end != std::wstring::npos)
		path.resize(end);
	RestoreWindow();
	// after the sender's SendMessage returns: it waits for this, and the search shouldn't make it
	auto copy = new std::wstring(std::move(path));
	if (!PostMessage(WM_SHOW_LOCKS, 0, reinterpret_cast<LPARAM>(copy)))
		delete copy;
	return TRUE;
}

LRESULT CMainFrame::OnShowLocks(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<std::wstring> path(reinterpret_cast<std::wstring*>(lParam));
	if (path)
		ShowLocks(*path);
	return 0;
}

void CMainFrame::ApplyFont() {
	auto dpi = ::GetDpiForWindow(m_hWnd);
	auto lf = AppSettings::Get().Font();
	if (lf.lfFaceName[0])
		lf.lfHeight = ::MulDiv(lf.lfHeight, dpi, 96);
	else
		// the list views' own default
		::SystemParametersInfoForDpi(SPI_GETICONTITLELOGFONT, sizeof(lf), &lf, 0, dpi);

	// the views switch to the new font before the old one is deleted
	CFont font;
	font.CreateFontIndirect(&lf);
	for (auto& v : m_Views)
		v.View->OnFontChanged(font);
	// the tabs too (the tab view recalculates their height and lays out its pages); it drops the font it created itself,
	// and from then on gets one for each DPI from here (OnDpiChanged)
	m_Tabs.SetFont(font);
	m_Font.Attach(font.Detach());
}

void CMainFrame::SetDarkMode(bool dark) {
	WTLHelper::SwitchToMode(dark ? DarkModeKind::Dark : DarkModeKind::Light, m_hWnd);

	// menu icon bitmaps are drawn on the current menu background, so rebuild them for the new mode
	InitMenu(GetMenu());

	CStatusBarCtrl(m_hWndStatusBar).SetBkColor(dark ? DarkMode::getBackgroundColor() : CLR_DEFAULT);

	for (auto& v : m_Views)
		v.View->OnThemeChanged(dark);

	::EnumThreadWindows(::GetCurrentThreadId(), [](auto h, auto) {
		::RedrawWindow(h, nullptr, nullptr, RDW_ERASENOW | RDW_INTERNALPAINT | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
		return TRUE;
		}, 0);

	DrawMenuBar();
}

HWND CMainFrame::GetHwnd() const {
	return m_hWnd;
}

CUpdateUIBase& CMainFrame::GetUI() {
	return *this;
}

void CMainFrame::SetStatusText(int index, PCWSTR text) {
	m_StatusBar.SetText(index, text);
}

BOOL CMainFrame::ShowContextMenu(HMENU hMenu, POINT const& pt, DWORD flags) {
	// commands land in the frame and are routed to the active view; a row menu gets Copy <column> for the cell it was
	// opened on
	auto view = m_ActiveView;
	return ListMenu::Track(hMenu, pt, flags, m_hWnd, [view](HWND hList, int row) {
		return view ? view->GetTreeColumnText(hList, row) : std::nullopt;
		});
}

HIMAGELIST CMainFrame::GetImageList() const {
	return m_Images;
}

int CMainFrame::GetIconIndex(UINT iconId) const {
	auto it = m_IconIndices.find(iconId);
	return it == m_IconIndices.end() ? -1 : it->second;
}

int CMainFrame::GetProcessIcon(ProcessInfoEx& process) {
	return GetProcessIcon(process.GetImagePath());
}

int CMainFrame::GetProcessIcon(std::wstring const& path) {
	auto defaultIcon = GetIconIndex(IDI_PROCESS);
	if (path.empty())
		return defaultIcon;

	CString key(path.c_str());
	key.MakeLower();
	if (auto it = m_ProcessIcons.find((PCWSTR)key); it != m_ProcessIcons.end())
		return it->second;

	CIcon hIcon(ExtractFileIcon(path, DpiHelper::SmallIconSize(m_hWnd)));
	int index = hIcon ? m_Images.AddIcon(hIcon) : defaultIcon;
	m_ProcessIcons.insert({ (PCWSTR)key, index });
	return index;
}

ProcessManager& CMainFrame::GetProcessManager() {
	return m_ProcessManager;
}

IView* CMainFrame::ActivateTab(TabType type) {
	int page = FindPage(type);
	if (page < 0) {
		// opening it activates it
		auto view = OpenTab(type);
		UpdateTabCommands();
		SaveTabs();
		return view;
	}
	m_Tabs.SetActivePage(page);
	return GetPageView(page)->View;
}

void CMainFrame::GoToKernelModule(std::wstring const& path) {
	Jump([&] {
		if (auto view = ActivateTab(TabType::KernelModules); view && !view->ShowKernelModule(path))
			AtlMessageBox(m_hWnd, std::format(L"{} isn't loaded.", path).c_str(), IDR_MAINFRAME, MB_ICONINFORMATION);
		});
}

std::optional<CMainFrame::Place> CMainFrame::CurrentPlace() const {
	auto v = GetPageView(m_Tabs.GetActivePage());
	if (!v || !v->View)
		return std::nullopt;
	return Place{ v->Type, v->View->GetNavigationKey() };
}

void CMainFrame::Jump(std::function<void()> const& go) {
	auto from = CurrentPlace();
	go();
	// a Go to that found nothing (a message box said so) may have stayed where it was
	if (auto to = CurrentPlace(); from && !(to && *to == *from))
		m_History.Jumped(*from);
	UpdateNavCommands();
}

void CMainFrame::Navigate(bool back) {
	auto current = CurrentPlace();
	if (!current)
		return;
	auto place = back ? m_History.Back(*current) : m_History.Forward(*current);
	if (place) {
		// a closed tab opens again (where it was, if Reopen Closed Tab knows); what was selected may be gone, and then
		// the tab is all there is
		IView* view = nullptr;
		if (FindPage(place->Tab) < 0) {
			view = OpenTab(place->Tab, m_ClosedTabs.FindPage(place->Tab).value_or(-1));
			UpdateTabCommands();
			SaveTabs();
		}
		else
			view = ActivateTab(place->Tab);
		if (view && !place->Key.empty())
			view->ShowNavigationKey(place->Key);
	}
	UpdateNavCommands();
}

void CMainFrame::UpdateNavCommands() {
	UIEnable(ID_NAV_BACK, m_History.CanGoBack());
	UIEnable(ID_NAV_FORWARD, m_History.CanGoForward());
}

LRESULT CMainFrame::OnNavigate(WORD /*wNotifyCode*/, WORD id, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Navigate(id == ID_NAV_BACK);
	return 0;
}

LRESULT CMainFrame::OnAppCommand(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	switch (GET_APPCOMMAND_LPARAM(lParam)) {
		case APPCOMMAND_BROWSER_BACKWARD: Navigate(true); return TRUE;
		case APPCOMMAND_BROWSER_FORWARD: Navigate(false); return TRUE;
	}
	bHandled = FALSE;
	return 0;
}

LRESULT CMainFrame::OnOpenPEFile(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY,
		L"PE files (*.exe;*.dll;*.sys;*.ocx;*.cpl;*.scr;*.efi;*.mui;*.drv)\0*.exe;*.dll;*.sys;*.ocx;*.cpl;*.scr;*.efi;*.mui;*.drv\0All files (*.*)\0*.*\0", m_hWnd);
	if (dlg.DoModal(m_hWnd) == IDOK) {
		CPEFileDlg details(dlg.m_szFileName);
		details.DoModal(m_hWnd);
	}
	return 0;
}

LRESULT CMainFrame::OnShowObjectPath(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<std::wstring> path(reinterpret_cast<std::wstring*>(lParam));
	if (!path)
		return 0;
	// from a property sheet, which has the foreground: the frame comes up over it
	if (IsIconic())
		ShowWindow(SW_RESTORE);
	SetForegroundWindow(m_hWnd);
	Jump([&] {
		if (auto view = ActivateTab(TabType::ObjectManager))
			view->ShowObjectPath(*path);
		});
	return 0;
}

LRESULT CMainFrame::OnDropFiles(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// each file in Image Details, one after the other
	auto drop = reinterpret_cast<HDROP>(wParam);
	std::vector<std::wstring> files;
	auto count = ::DragQueryFile(drop, 0xFFFFFFFF, nullptr, 0);
	for (UINT i = 0; i < count; i++) {
		WCHAR path[MAX_PATH * 2];
		if (::DragQueryFile(drop, i, path, _countof(path)))
			files.push_back(path);
	}
	::DragFinish(drop);
	::SetForegroundWindow(m_hWnd);
	// a folder (or with Shift, a file): who's locking it, the first one; files: their image details
	bool shift = ::GetKeyState(VK_SHIFT) < 0;
	for (auto& file : files) {
		auto attributes = ::GetFileAttributes(file.c_str());
		if (attributes != INVALID_FILE_ATTRIBUTES && ((attributes & FILE_ATTRIBUTE_DIRECTORY) || shift)) {
			ShowLocks(file);
			return 0;
		}
	}
	for (auto& file : files) {
		CPEFileDlg details(file);
		details.DoModal(m_hWnd);
	}
	return 0;
}

void CMainFrame::GoToService(std::wstring const& name) {
	Jump([&] {
		if (auto view = ActivateTab(TabType::Services); view && !view->ShowService(name))
			AtlMessageBox(m_hWnd, std::format(L"There's no service {}.", name).c_str(), IDR_MAINFRAME, MB_ICONINFORMATION);
		});
}

void CMainFrame::ShowDevice(WinSys::DeviceInfo device) {
	auto icon = CDevicesView::LoadClassIcon(device.ClassGuid, ::GetSystemMetricsForDpi(SM_CXICON, ::GetDpiForWindow(m_hWnd)));
	CDeviceResourcesDlg dlg(std::move(device), icon, [this](std::wstring const& path) { GoToDriver(path); });
	dlg.DoModal(m_hWnd);
}

void CMainFrame::GoToDriver(std::wstring const& path) {
	Jump([&] {
		if (auto view = ActivateTab(TabType::Drivers); view && !view->ShowDriver(path))
			AtlMessageBox(m_hWnd, std::format(L"No driver service has {} as its image.", path).c_str(), IDR_MAINFRAME, MB_ICONINFORMATION);
		});
}

void CMainFrame::GoToLinuxProcess(std::wstring const& distro, uint32_t pid) {
	Jump([&] {
		if (auto view = ActivateTab(TabType::Wsl); view && !view->ShowLinuxProcess(distro, pid))
			AtlMessageBox(m_hWnd, std::format(L"Process {} isn't in {} anymore.", pid, distro).c_str(), IDR_MAINFRAME, MB_ICONINFORMATION);
		});
}

void CMainFrame::GoToWslDistro(std::wstring const& name, std::wstring const& id) {
	Jump([&] {
		if (auto view = ActivateTab(TabType::Wsl); view && (!name.empty() || !id.empty()) && !view->ShowWslDistro(name, id))
			AtlMessageBox(m_hWnd, std::format(L"No WSL distribution {} is installed.", name.empty() ? id : name).c_str(), IDR_MAINFRAME, MB_ICONINFORMATION);
		});
}

void CMainFrame::OnFinderHover(HWND hWnd) {
	if (!hWnd) {
		if (m_FinderSavedStatus)
			m_StatusBar.SetPaneText(ID_DEFAULT_PANE, m_FinderSavedStatus->c_str());
		m_FinderSavedStatus.reset();
		return;
	}
	if (!m_FinderSavedStatus) {
		CString text;
		m_StatusBar.GetPaneText(ID_DEFAULT_PANE, text);
		m_FinderSavedStatus = (PCWSTR)text;
	}
	DWORD pid = 0;
	::GetWindowThreadProcessId(hWnd, &pid);
	// InternalGetWindowText sends no message, so a hung window can't hang the drag
	WCHAR title[128]{}, className[64]{};
	::InternalGetWindowText(hWnd, title, _countof(title));
	::GetClassName(hWnd, className, _countof(className));
	auto name = m_ProcessManager.GetProcessNameById(pid);
	m_StatusBar.SetPaneText(ID_DEFAULT_PANE, std::format(L"{} ({}): {} [{}]",
		name.empty() ? L"<unknown>" : name, pid, *title ? title : L"<no title>", className).c_str());
}

void CMainFrame::OnWindowFound(HWND hWnd) {
	// the window's tree and properties; with Shift, its process in the Processes tab (as before)
	if (::GetKeyState(VK_SHIFT) < 0) {
		DWORD pid = 0;
		if (::GetWindowThreadProcessId(hWnd, &pid))
			GoToProcess(pid);
		return;
	}
	RestoreWindow();
	ShowWindowTree(m_hWnd, hWnd, [this](uint32_t pid) { return m_ProcessManager.GetProcessNameById(pid); },
		[this](uint32_t pid) { GoToProcess(pid); });
}

void CMainFrame::GoToProcess(uint32_t pid) {
	Jump([&] {
		if (auto view = ActivateTab(TabType::Processes))
			view->ShowProcess(pid);
		});
}
