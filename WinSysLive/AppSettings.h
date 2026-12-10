#pragma once

#include <Settings.h>

struct AppSettings : Settings {
	BEGIN_SETTINGS(AppSettings)
		SETTING(DarkMode, 0, SettingType::Bool);
		SETTING(FollowWindowsTheme, 0, SettingType::Bool);	// Options > Dark Mode > Same as Windows: DarkMode is then ignored
		SETTING(UpdateInterval, 1000, SettingType::Int32);
		SETTING(NewHighlight, 2, SettingType::Int32);	// seconds: new items are highlighted (Highlight.h)
		SETTING(ExitedHighlight, 1, SettingType::Int32);	// seconds: exited, closed or removed items are
		SETTING(ActiveTab, 0, SettingType::Int32);	// among the open tabs
		SETTING_STRING(Tabs, L"Processes,Performance,Services");	// the open tabs' keys (CMainFrame::s_Tabs), in tab order
		SETTING(ProcessTreeMode, 1, SettingType::Bool);
		SETTING(ToolBar, 1, SettingType::Bool);	// View > Toolbar
		SETTING(StatusBar, 1, SettingType::Bool);	// View > Status Bar
		SETTING(PerfPage, 0, SettingType::Int32);	// before PerfPageKey: the page's index, which drives coming and going shift
		SETTING(PerfShowProcessors, 1, SettingType::Bool);	// the CPU page's per-processor graphs
		SETTING_STRING(PerfPageKey, L"");	// the Performance view's page: "CPU", "Disk:C", "GPU:0"... (CPerfView::PageKey)
		SETTING(ProcessLowerPane, 0, SettingType::Bool);
		SETTING(ProcessKeepSelectionVisible, 0, SettingType::Bool);	// scroll to the selection on every update (Processes, Object Manager)
		SETTING(ShowUnnamedHandles, 1, SettingType::Bool);	// the Handles pages: off, only the handles with a name
		// View > Hide Processes
		SETTING(ProcessHideOtherUsers, 0, SettingType::Bool);
		SETTING(ProcessHideServices, 0, SettingType::Bool);
		SETTING(ProcessHideWindows, 0, SettingType::Bool);
		SETTING(ProcessHideSigned, 0, SettingType::Bool);
		SETTING(ProcessSplitterPos, 60, SettingType::Int32);	// percent of the height for the process list
		SETTING_STRING(ProcessColumns, L"");	// see ColumnLayout::Parse
		SETTING_STRING(ProcessSort, L"");	// the sort column's key and the direction ("CPU:desc"); empty: unsorted
		SETTING_STRING(ProcessPinned, L"");	// Process > Pin to Top: image names, "name|name" (PinnedProcesses)
		SETTING_STRING(ServiceColumns, L"");
		SETTING_STRING(ThreadColumns, L"");
		SETTING_STRING(ModuleColumns, L"");
		SETTING_STRING(HandleColumns, L"");
		SETTING_STRING(NetworkColumns, L"");
		SETTING_STRING(IpcColumns, L"");	// the RPC/ALPC tab
		SETTING_STRING(ZombieColumns, L"");	// the Zombie Processes tab
		SETTING_STRING(ThreadsViewColumns, L"");	// the Threads tab
		SETTING(ThreadsHideIdle, 0, SettingType::Bool);
		SETTING(ThreadsHideIdleProcess, 1, SettingType::Bool);
		SETTING(TimelineHideThroughout, 1, SettingType::Bool);
		SETTING(ThreadsGroupByProcess, 0, SettingType::Bool);
		SETTING(TimelineGrouping, 0, SettingType::Int32);	// TimelineModel::Grouping
		SETTING(SearchEngine, 0, SettingType::Int32);	// SearchOnline::Engine
		SETTING_STRING(ObjectTypeColumns, L"");	// the Object Types tab
		SETTING_STRING(ObjectManagerColumns, L"");	// the Object Manager tab
		SETTING_STRING(PoolTagColumns, L"");	// the Pool Tags tab
		SETTING_STRING(DiskColumns, L"");	// the Disk tab
		SETTING(CheckForUpdates, 0, SettingType::Int32);	// once a day at startup (UpdateChecker)
		SETTING_STRING(LastUpdateCheck, L"");	// FILETIME, as a number
		SETTING(HistoryEvents, 0x3F, SettingType::Int32);	// the History tab's kinds of events, 1 << HistoryRecorder::Event
		SETTING_STRING(ObjectManagerPath, L"\\");	// its directory
		SETTING(ObjectManagerSplitterPos, 25, SettingType::Int32);	// the tree's width, in percent
		SETTING_STRING(VirusTotalKey, L"");	// the API key, DPAPI-encrypted (VirusTotalChecker::Protect), as hex
		SETTING(VirusTotalRate, 4, SettingType::Int32);	// requests a minute
		SETTING_STRING(KernelModuleColumns, L"");	// the Kernel Modules tab
		SETTING_STRING(AutorunsColumns, L"");	// the Autoruns tab
		SETTING_STRING(DeviceColumns, L"");	// the Devices tab
		SETTING_STRING(WslColumns, L"");	// the WSL tab
		SETTING(WslShowThreads, 0, SettingType::Bool);	// the WSL tab shows the processes' threads
		SETTING(WslTreeMode, 1, SettingType::Bool);	// the WSL tab's processes by parent (else flat under their distributions)
		SETTING(WslLowerPane, 0, SettingType::Bool);	// the WSL tab's lower pane (the selected process's details)
		SETTING(WslSplitterPos, 60, SettingType::Int32);	// percent of the WSL tab's height for the tree
		SETTING_STRING(WslThreadColumns, L"");	// the WSL tab's lower pane's Threads page
		SETTING(MemoryFlatList, 0, SettingType::Bool);	// the process sheet's Memory page: every region a row, no allocations' tree
		SETTING_STRING(WslFileColumns, L"");	// its File Descriptors page
		SETTING_STRING(WslModuleColumns, L"");	// its Modules page
		SETTING_STRING(WslEnvironmentColumns, L"");	// a Linux process's property sheet's Environment page
		SETTING_STRING(WslMemoryColumns, L"");	// its Memory page
		SETTING_STRING(WslNetworkColumns, L"");	// its Network page
		SETTING_STRING(WslLimitsColumns, L"");	// its Limits page
		SETTING_STRING(RegistryColumns, L"");	// the Registry tab
		SETTING_STRING(EventColumns, L"");	// the Events tab
		SETTING(EventsWarnings, 1, SettingType::Bool);
		SETTING(EventsInformation, 0, SettingType::Bool);
		SETTING(EventsSecurity, 1, SettingType::Bool);	// before EventsLogs: whether Security was read (EventsLogs' default)
		SETTING_STRING(EventsLogs, L"");	// the Events tab's logs, separated by '|'; empty: System, Application and Security
		SETTING(EventsHours, 24, SettingType::Int32);
		SETTING(DevicesByConnection, 0, SettingType::Bool);
		SETTING(DevicesShowHidden, 0, SettingType::Bool);
		SETTING(DevicesShowDisconnected, 0, SettingType::Bool);
		SETTING_STRING(AlertRules, L"");	// CAlerts: one rule a line, Kind|Enabled|Threshold|Seconds|Pattern
		SETTING_STRING(CommandPaletteRecent, L"");	// the command palette's last commands, newest first, as IDs separated by commas
		SETTING_STRING(TotalPEPath, L"");	// TotalPE.exe where the user pointed to it (Open in TotalPE), when it wasn't found
		SETTING(AutorunsHideMicrosoft, 1, SettingType::Bool);	// the Autoruns tab leaves out entries signed by Microsoft
		SETTING_STRING(DriverColumns, L"");	// the Kernel Modules tab's, from when it was the Drivers tab: read while KernelModuleColumns is empty
		SETTING_STRING(DriverServiceColumns, L"");	// the Drivers tab (driver services)
		SETTING_STRING(UserColumns, L"");
		SETTING(UsersGroupByAccount, 0, SettingType::Bool);	// the Users tab groups the processes by account, not by session
		SETTING_STRING(RunHistory, L"");	// File > Run and Run As: the last command lines, newest first, one a line
		SETTING_STRING(RunAsUser, L"");	// File > Run As: the last user name (never the password)
		SETTING(ResolveSymbols, 1, SettingType::Bool);
		// the Symbol Settings (see SymbolPathOptions)
		SETTING(SymbolUseEnvPath, 1, SettingType::Bool);
		SETTING(SymbolServerEnabled, 1, SettingType::Bool);
		SETTING_STRING(SymbolServerUrl, L"https://msdl.microsoft.com/download/symbols");
		SETTING_STRING(SymbolCache, L"");	// empty: TotalPE's symbol cache
		SETTING_STRING(SymbolExtraPaths, L"");
		SETTING_STRING(ProcessColors, L"");	// see ProcessColors::Load
		// the views' font, its height at 96 DPI; no face name: the default font
		SETTING(Font, LOGFONT{}, SettingType::Binary);
		SETTING(TrayIcon, 1, SettingType::Bool);	// the CPU graph in the notification area
		SETTING_STRING(ProcessRules, L"");	// ProcessRule::FormatRules
		SETTING_STRING(TrayIcons, L"");	// Key:Mode per icon (CTrayIcons::Load); empty: TrayIcon's CPU graph
		SETTING(MinimizeToTray, 0, SettingType::Bool);	// minimized, the window leaves the taskbar
		SETTING(CloseToTray, 0, SettingType::Bool);	// the close button hides the window; Exit exits
		SETTING(RecordFromStartup, 0, SettingType::Bool);	// the frame holds the recorders from its start (Recorders::Holder)
		SETTING(AlwaysOnTop, 0, SettingType::Bool);
		SETTING(LeakWatch, 0, SettingType::Bool);	// Options > Leak Watch: the frame samples the processes for leaks (LeakWatcher)
		SETTING(SingleInstance, 0, SettingType::Bool);	// starting the app again brings the running instance to the front
		SETTING(GlobalHotKey, 0, SettingType::Int32);	// GlobalHotKey.h: the hotkey control's value; 0: none
		SETTING(ResolveAddresses, 1, SettingType::Bool);	// connections' addresses by their DNS names (AddressResolver)
	END_SETTINGS

	DEF_SETTING(DarkMode, int)
	DEF_SETTING(FollowWindowsTheme, int)
	DEF_SETTING(UpdateInterval, int)
	DEF_SETTING(NewHighlight, int)
	DEF_SETTING(ExitedHighlight, int)
	DEF_SETTING(ActiveTab, int)
	DEF_SETTING_STRING(Tabs)
	DEF_SETTING(ProcessTreeMode, int)
	DEF_SETTING(ToolBar, int)
	DEF_SETTING(StatusBar, int)
	DEF_SETTING(PerfPage, int)
	DEF_SETTING_STRING(PerfPageKey)
	DEF_SETTING(PerfShowProcessors, int)
	DEF_SETTING(ProcessLowerPane, int)
	DEF_SETTING(ProcessKeepSelectionVisible, int)
	DEF_SETTING(ShowUnnamedHandles, int)
	DEF_SETTING(ProcessHideOtherUsers, int)
	DEF_SETTING(ProcessHideServices, int)
	DEF_SETTING(ProcessHideWindows, int)
	DEF_SETTING(ProcessHideSigned, int)
	DEF_SETTING(ProcessSplitterPos, int)
	DEF_SETTING_STRING(ProcessColumns)
	DEF_SETTING_STRING(ProcessSort)
	DEF_SETTING_STRING(ProcessPinned)
	DEF_SETTING_STRING(ServiceColumns)
	DEF_SETTING_STRING(ThreadColumns)
	DEF_SETTING_STRING(ModuleColumns)
	DEF_SETTING_STRING(HandleColumns)
	DEF_SETTING_STRING(NetworkColumns)
	DEF_SETTING_STRING(IpcColumns)
	DEF_SETTING_STRING(ZombieColumns)
	DEF_SETTING_STRING(ThreadsViewColumns)
	DEF_SETTING(ThreadsHideIdle, int)
	DEF_SETTING(ThreadsHideIdleProcess, int)
	DEF_SETTING(TimelineHideThroughout, int)
	DEF_SETTING(ThreadsGroupByProcess, int)
	DEF_SETTING(TimelineGrouping, int)
	DEF_SETTING(SearchEngine, int)
	DEF_SETTING_STRING(ObjectTypeColumns)
	DEF_SETTING_STRING(ObjectManagerColumns)
	DEF_SETTING_STRING(PoolTagColumns)
	DEF_SETTING_STRING(DiskColumns)
	DEF_SETTING(HistoryEvents, int)
	DEF_SETTING(CheckForUpdates, int)
	DEF_SETTING_STRING(LastUpdateCheck)
	DEF_SETTING_STRING(ObjectManagerPath)
	DEF_SETTING(ObjectManagerSplitterPos, int)
	DEF_SETTING_STRING(VirusTotalKey)
	DEF_SETTING(VirusTotalRate, int)
	DEF_SETTING_STRING(KernelModuleColumns)
	DEF_SETTING_STRING(AutorunsColumns)
	DEF_SETTING_STRING(DeviceColumns)
	DEF_SETTING_STRING(WslColumns)
	DEF_SETTING(WslShowThreads, int)
	DEF_SETTING(WslTreeMode, int)
	DEF_SETTING(WslLowerPane, int)
	DEF_SETTING(WslSplitterPos, int)
	DEF_SETTING_STRING(WslThreadColumns)
	DEF_SETTING(MemoryFlatList, int)
	DEF_SETTING_STRING(WslFileColumns)
	DEF_SETTING_STRING(WslModuleColumns)
	DEF_SETTING_STRING(WslEnvironmentColumns)
	DEF_SETTING_STRING(WslMemoryColumns)
	DEF_SETTING_STRING(WslNetworkColumns)
	DEF_SETTING_STRING(WslLimitsColumns)
	DEF_SETTING_STRING(RegistryColumns)
	DEF_SETTING_STRING(EventColumns)
	DEF_SETTING(EventsWarnings, int)
	DEF_SETTING(EventsInformation, int)
	DEF_SETTING(EventsSecurity, int)
	DEF_SETTING_STRING(EventsLogs)
	DEF_SETTING(EventsHours, int)
	DEF_SETTING(DevicesByConnection, int)
	DEF_SETTING(DevicesShowHidden, int)
	DEF_SETTING(DevicesShowDisconnected, int)
	DEF_SETTING_STRING(CommandPaletteRecent)
	DEF_SETTING_STRING(TotalPEPath)
	DEF_SETTING_STRING(AlertRules)
	DEF_SETTING(AutorunsHideMicrosoft, int)
	DEF_SETTING_STRING(DriverColumns)
	DEF_SETTING_STRING(DriverServiceColumns)
	DEF_SETTING_STRING(UserColumns)
	DEF_SETTING(UsersGroupByAccount, int)
	DEF_SETTING_STRING(RunHistory)
	DEF_SETTING_STRING(RunAsUser)
	DEF_SETTING_STRING(ProcessColors)
	DEF_SETTING(ResolveSymbols, int)
	DEF_SETTING(SymbolUseEnvPath, int)
	DEF_SETTING(SymbolServerEnabled, int)
	DEF_SETTING_STRING(SymbolServerUrl)
	DEF_SETTING_STRING(SymbolCache)
	DEF_SETTING_STRING(SymbolExtraPaths)
	DEF_SETTING(Font, LOGFONT)
	DEF_SETTING(TrayIcon, int)
	DEF_SETTING(MinimizeToTray, int)
	DEF_SETTING(CloseToTray, int)
	DEF_SETTING(RecordFromStartup, int)
	DEF_SETTING_STRING(TrayIcons)
	DEF_SETTING_STRING(ProcessRules)
	DEF_SETTING(AlwaysOnTop, int)
	DEF_SETTING(LeakWatch, int)
	DEF_SETTING(SingleInstance, int)
	DEF_SETTING(GlobalHotKey, int)
	DEF_SETTING(ResolveAddresses, int)

	static constexpr PCWSTR MainWindowPlacement = L"MainWindowPlacement";
};
