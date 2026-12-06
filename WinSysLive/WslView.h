#pragma once

#include "BarFont.h"

#include "resource.h"
#include "ViewBase.h"
#include <TreeListView/include/TreeListView.h>
#include <WinSys/Wsl.h>
#include "ColumnLayout.h"
#include "FilterBox.h"
#include "WslLowerPane.h"
#include "WslDistroSheet.h"
#include <CustomSplitterWindow.h>
#include "WslWatch.h"

//
// The WSL tab: the installed WSL distributions (WinSys WslDistros: docker-desktop's too) and, under each running WSL 2
// one, its Linux processes as a tree by parent (or flat under it: Process Tree, Ctrl+T, the WslTreeMode setting), read by a helper in the distribution (WinSys
// WslProcessMonitor: one wsl.exe each, asked for a frame on every refresh, the previous request's frame taken), the
// shared WslWatch's, which History and Alerts may hold too (it asks which distributions run every few seconds, and
// tells the tab, WM_WSL_RUNNING; a helper starts for each running one and stops when the distribution does or the
// watcher's last owner goes, keeping the distribution running meanwhile, as any process in it does; the tab says what
// the frames should have besides the processes: WantsFor). Opened while the watcher runs, the tab starts from its last
// frames. WSL 1 distributions' processes are Windows pico
// processes, in the Processes tab. CPU is a share of all of the VM's processors; memory is the resident set. New
// processes are green and exited ones red for a while. Show Threads (the toolbar's, the WslShowThreads setting) has the
// helper read every thread's stat too, and puts a process's threads under it, before its child processes (a thread's
// TID in the PID column, its process's PID in Parent PID). The context menu: Properties (also double-click and
// Alt+Enter: CWslProcessSheet), Terminate (SIGTERM) and Kill (SIGKILL), as root in the distribution, after a
// confirmation; Copy, Copy Command Line. The helpers run as root, so the lower pane
// (Lower Pane, Ctrl+L: CWslLowerPane, below the tree in a splitter) can show any process's details: the selected
// process's (a thread's row: its process's), asked of its distribution's helper with each frame, for the page shown.
//
class CWslView :
	public CViewBase<CWslView> {
public:
	using CViewBase::CViewBase;

	CString GetTitle() const override;
	bool CanCopy() const override {
		if (m_LowerPane && m_Pane.HasFocus())
			return m_Pane.CanCopy();
		return GetSelectedRow() != nullptr;
	}
	HWND GetExportList() override {
		return m_Tree.GetListCtrl();
	}
	std::optional<std::wstring> GetTreeColumnText(HWND hList, int row) override {
		if (hList != m_Tree.GetListCtrl())
			return std::nullopt;
		auto item = m_Tree.GetVisibleItem(row);
		return item ? m_Tree.GetCellText(item, 0) : std::wstring();
	}
	void OnActivate(bool active) override;
	void OnFrameIdle() override;
	void OnRefresh(bool active) override;
	void OnThemeChanged(bool dark) override;
	void OnFontChanged(HFONT font) override;
	void SaveSettings() override {
		SaveColumns();
		SaveLayout();
	}
	bool ShowLinuxProcess(std::wstring const& distro, uint32_t pid) override {
		return SelectProcess(distro, pid);
	}
	bool ShowWslDistro(std::wstring const& name, std::wstring const& id) override;
	void OnDpiChanged(UINT /*dpi*/) override {
		m_Tree.SetImageList(Frame()->GetImageList(), LVSIL_SMALL);
		m_Pane.ResetImageList();
		LayoutBar();
	}
	// the toolbar's band takes the rest of the row (the rebar gives a row's extra width to its first band, the filter's)
	void UpdateLayout(BOOL resizeBars = TRUE);

	static constexpr UINT WM_WSL_RUNNING = WM_APP + 0x1E3;	// the watcher's poll answered (WslWatch::AddListener)
	static constexpr UINT WM_WSL_ACTION = WM_APP + 0x1E4;	// lParam: a new ActionResult, the receiver's to delete

	BEGIN_MSG_MAP(CWslView)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		MESSAGE_HANDLER(WM_WSL_RUNNING, OnRunning)
		MESSAGE_HANDLER(WM_WSL_ACTION, OnActionDone)
		MESSAGE_HANDLER(WM_WSL_GOTO_PROCESS, OnGoToProcess)
		MESSAGE_HANDLER(WM_TIMER, OnTimer)
		COMMAND_HANDLER(IDC_VIEW_FILTER, EN_CHANGE, OnFilterChanged)
		// the toolbar's, which comes to the view itself (through the rebar), not routed by the frame
		COMMAND_ID_HANDLER(ID_WSL_SHOWTHREADS, OnShowThreads)
		COMMAND_ID_HANDLER(ID_WSL_FINDFILES, OnFindFiles)
		COMMAND_ID_HANDLER(ID_WSL_PORTS, OnPorts)
		NOTIFY_CODE_HANDLER(TLVN_GETDISPINFO, OnGetDispInfo)
		NOTIFY_CODE_HANDLER(TLVN_SORT, OnSort)
		NOTIFY_CODE_HANDLER(TLVN_SELCHANGED, OnSelectionChanged)
		NOTIFY_CODE_HANDLER(NM_RCLICK, OnRightClick)
		NOTIFY_CODE_HANDLER(NM_DBLCLK, OnDoubleClick)
		NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnCustomDraw)
		CHAIN_MSG_MAP(CViewBase<CWslView>)
	ALT_MSG_MAP(1)
		COMMAND_ID_HANDLER(ID_EDIT_COPY, OnCopy)
		COMMAND_ID_HANDLER(ID_EDIT_FIND, OnFind)
		COMMAND_ID_HANDLER(ID_VIEW_SELECTCOLUMNS, OnSelectColumns)
		COMMAND_ID_HANDLER(ID_COLUMN_HIDE, OnHideColumn)
		COMMAND_ID_HANDLER(ID_COLUMN_RESET, OnResetColumns)
		COMMAND_ID_HANDLER(ID_VIEW_LOWERPANE, OnToggleLowerPane)
		COMMAND_ID_HANDLER(ID_VIEW_PROCESSTREE, OnToggleTree)
		COMMAND_ID_HANDLER(ID_VIEW_PROPERTIES, OnProperties)
		CHAIN_MSG_MAP_ALT(CViewBase<CWslView>, 1)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum class Column {
		Name, Pid, ParentPid, User, State, Cpu, CpuTime, Threads, Resident, Private, Shared, Swap, Virtual, StartTime,
		CommandLine, Processes, Executable, WorkingDirectory, ProcessGroup, Session, Terminal, Cgroup, PidNamespace,
		Pss, Uss, Dirty,
		_Count
	};

	// a process (or a thread): its distribution, PID (TID) and start (an ID is reused)
	struct Key {
		std::wstring Distro;
		uint32_t Pid;
		uint64_t StartTicks;
		bool operator==(Key const&) const = default;
	};
	struct KeyHash {
		size_t operator()(Key const& k) const {
			return std::hash<std::wstring>()(k.Distro) ^ (std::hash<uint64_t>()(((uint64_t)k.Pid << 40) ^ k.StartTicks) << 1);
		}
	};

	// a distribution, a process under it, or a thread under its process
	struct Row {
		bool IsDistro{ false };
		bool IsThread{ false };
		HTLITEM Item{ nullptr };
		HTLITEM ParentItem{ nullptr };	// the item it's under now (TLV_ROOT for a distribution)
		std::wstring Distro;
		// distribution rows
		WinSys::WslDistro Info;
		bool Running{ false };
		int Processes{ 0 };
		uint32_t Threads{ 0 };
		float Cpu{ 0 };
		uint64_t Resident{ 0 };
		uint64_t Pss{ 0 };	// its processes' proportional set sizes (those read): its share of the VM's memory
		bool HasPss{ false };
		// process rows
		WinSys::WslProcess Process;
		// thread rows (and the process's User)
		WinSys::WslThread Thread;
		std::wstring User;
		// process and thread rows
		std::optional<Key> Parent;	// the row it's under (a thread's: its process); nothing: the distribution's
		int64_t StartTime{ 0 };		// FILETIME
		uint64_t PrevTicks{ 0 };	// user and system ticks at the previous frame, for the CPU rate
		bool HasPrev{ false };
		int NewTicks{ 0 }, ExitTicks{ 0 };	// highlighted while above 0; exited while ExitTicks counts down
		bool Exited{ false };
	};

	// a running distribution (its helper the watcher's) and what the CPU rates need
	struct Monitor {
		WinSys::WslProcessMonitor const* Helper{ nullptr };	// the watcher's, to tell a helper started again
		uint64_t PrevTotalTicks{ 0 };
		bool Loaded{ false };	// a frame came: later processes are new
		bool ThreadsLoaded{ false };	// a frame with threads came: later threads are new
		WinSys::WslSystem System;
		WinSys::WslFrame Last;
	};

	LRESULT OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnRunning(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnActionDone(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	// a distribution sheet's Go to Process (it's on a thread of its own)
	LRESULT OnGoToProcess(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSelectColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnHideColumn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnResetColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnSort(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnRightClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	// the selected process's property sheet (CWslProcessSheet)
	LRESULT OnProperties(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnFind(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnShowThreads(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnFindFiles(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	// Ports (CWslPortsDlg); Go to Process selects the socket's process
	LRESULT OnPorts(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	[[nodiscard]] std::vector<std::wstring> GetRunningDistros() const;
	LRESULT OnToggleLowerPane(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	// Process Tree (the frame's, Ctrl+T, the Processes view's too): processes under their parents, or flat under their distributions
	LRESULT OnToggleTree(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSelectionChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnTimer(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);

	// the lower pane follows the selection (a thread's row: its process; a distribution's: none)
	void UpdateDetails();
	// asks the target's helper for a frame with the pane's details now (a new target or page), not at the next refresh
	void RequestDetails();
	// what the distribution's next frame should have (the watcher's requester): the threads if shown, the pane's details
	// if its target is there, smaps_rollup if a column wants it
	[[nodiscard]] WslWatch::Wants WantsFor(std::wstring const& distro) const;
	// the distributions and the monitors from the watcher's last poll and helpers (a helper started again: its rows exited)
	void SyncWatch();
	// a column from smaps_rollup is shown (PSS, USS, Dirty): the helpers read every process's then, else not (it walks
	// each process's page tables: 26 ms for Ubuntu's 60 processes here)
	[[nodiscard]] bool WantsRollup() const;
	// the splitter's position and the pane's columns
	void SaveLayout() const;

	// the toolbar's images, font and band for the DPI
	void LayoutBar();
	// the frame's threads into their rows (only while they're shown)
	void SyncThreads(std::wstring const& distro, Monitor& monitor, std::unordered_map<uint32_t, uint64_t> const& starts, uint64_t totalDelta);
	// the thread rows go (Show Threads off)
	void RemoveThreads();

	// the distribution rows from the installed ones (a stopped one stays, with no processes)
	void SyncDistros(WslWatch::Poll const& state);
	// a running distribution's frame into its rows; its helper asked for the next
	void SyncProcesses(std::wstring const& distro, Monitor& monitor);
	// the rows to show and where, then the tree to match: rows whose place changed go (with their subtrees) and come
	// back under the right parent, parents first
	void ArrangeTree();
	void DeleteItem(Row& row);
	bool Matches(Row const& row) const;
	void UpdateStatus();

	std::vector<ColumnLayout::ShownColumn> GetShownColumns() const;
	void SetColumns(std::vector<ColumnLayout::ShownColumn> const& columns);
	void SaveColumns() const;
	void Sort();
	static int CALLBACK CompareItems(HTLITEM h1, HTLITEM h2, LPARAM lParam);
	int CompareRows(Row& r1, Row& r2) const;
	std::wstring GetColumnText(Row const& row, Column column) const;
	Row* GetSelectedRow() const;
	void ShowContextMenu(Row const& row, POINT pt);
	// a distribution's: Open Shell, Start, Terminate, Set as Default, Shut Down WSL
	void ShowDistroMenu(Row const& row, POINT pt);
	// Find Files (CWslFindDlg): selected, the distribution to search (else all running); Go to Process selects its row
	void FindFiles(std::wstring const& selected);
	// a process's row, the filter cleared if it hides it; false if it's not in the tree (gone since)
	bool SelectProcess(std::wstring const& distro, uint32_t pid);
	// runs a distribution action (WslDistros) on a thread of its own, as wsl.exe may take seconds; its failure is said
	// when it ends (WM_WSL_ACTION), and which distributions run is asked again at once
	void RunAction(std::wstring what, std::function<bool(std::wstring&)> action);
	void PollNow();
	struct ActionResult {
		std::wstring What, Error;
		bool Ok;
	};
	int m_ActionsRunning{ 0 };
	// asks first unless confirm is false (stop and continue)
	void Signal(Row const& row, PCWSTR signal, PCWSTR verb, bool confirm = true);
	void Renice(Row const& row);

	// the tree on top; the lower pane (the selected process's details) can be hidden
	CCustomHorSplitterWindow m_Splitter;
	CTreeListViewCtrl m_Tree;
	CWslLowerPane m_Pane;
	bool m_LowerPane{ false };
	// the pane follows a selection change after a pause, so moving through the tree with the keyboard doesn't ask the
	// helper for every process's details on the way
	enum { DetailsTimerId = 1, DetailsDelay = 150 };
	CFilterBox m_Filter;
	// node-based maps: Row* (the items' data) stays valid
	std::unordered_map<std::wstring, Row> m_Distros;
	// each distribution's totals, a sample a frame (a gap while it's stopped), for its sheet's Performance page
	std::unordered_map<std::wstring, std::shared_ptr<WslDistroHistory>> m_History;
	std::wstring m_FindText;	// Find Files' last search
	std::unordered_map<Key, Row, KeyHash> m_Processes;
	std::unordered_map<Key, Row, KeyHash> m_Threads;	// apart: a main thread's ID and start are its process's
	bool m_ShowThreads{ false };
	bool m_TreeMode{ true };	// processes under their parents; else flat, under their distributions
	CToolBarCtrl m_Bar;	// right of the filter: Show Threads
	CBarFont m_BarFont;
	std::shared_ptr<WslWatch> m_Watch;
	std::unordered_map<std::wstring, Monitor> m_Monitors;	// by distribution: those the watcher has a helper in
	std::optional<std::vector<std::wstring>> m_Running;	// the last answer; nothing: wsl.exe didn't run
	std::vector<Column> m_Columns;
	int m_MenuColumn{ -1 };
	int m_SortColumn{ -1 };
	bool m_SortAscending{ true };
	bool m_Active{ false };
};
