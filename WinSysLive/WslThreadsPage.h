#pragma once

#include <VirtualListView.h>
#include <WinSys/Wsl.h>
#include "ColumnLayout.h"
#include "FilterBox.h"
#include "resource.h"

//
// The Threads page of the WSL tab's lower pane: the threads of the selected Linux process, from the helper's details
// (WinSys WslDetails::Threads: each task's stat and wait channel), taken on every refresh that brought them. CPU is the
// thread's share of all of the VM's processors since the previous details, as in the tree; new threads are green and
// exited ones red for the highlight's ticks. The wait channel is the kernel function a thread sleeps in, which only
// root sees (the helper runs as root). The columns are chosen from the header's context menu and kept in the
// WslThreadColumns setting. With no rows, the list says why: no process, waiting for the helper, or the process exited.
//
class CWslThreadsPage :
	public CWindowImpl<CWslThreadsPage>,
	public CVirtualListView<CWslThreadsPage> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslThreadsPage", 0, COLOR_WINDOW)

	// what the empty list says
	enum class Status { NoProcess, Waiting, Gone, Shown };

	// no rows, and why
	void Clear(Status status);
	// the process's threads from its details; cpuTotalTicks: the frame's (all the VM's processors), clockTicks: the
	// distribution's ticks a second, uptime and readTime to make the start times
	void Update(WinSys::WslDetails const& details, uint64_t cpuTotalTicks, uint32_t clockTicks, double uptime, int64_t readTime);
	// Ctrl+F while the page has the focus
	void FocusFilter() {
		m_Filter.Focus();
	}
	void SetListFont(HFONT font) {
		m_List.SetFont(font);
		m_Filter.SetFont(font);
		m_List.GetHeader().Invalidate();
	}
	bool CanCopy() const {
		return m_List.GetSelectedCount() > 0;
	}
	void Copy() {
		BOOL handled;
		OnCopy(0, ID_PAGE_COPY, nullptr, handled);
	}
	HWND GetList() const {
		return m_List;
	}
	// puts the column layout in its setting and saves it (also done when the page is destroyed)
	void SaveColumns() const;

	// CVirtualListView
	CString GetColumnText(HWND, int row, int col) const;
	void DoSort(SortInfo const* si);
	int GetSaveColumnRange(HWND, int&) const;

	BEGIN_MSG_MAP(CWslThreadsPage)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_SETFOCUS, OnSetFocus)
		MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
		COMMAND_HANDLER(IDC_PAGE_FILTER, EN_CHANGE, OnFilterChanged)
		COMMAND_ID_HANDLER(ID_PAGE_COPY, OnCopy)
		COMMAND_ID_HANDLER(ID_COLUMN_HIDE, OnHideColumn)
		COMMAND_ID_HANDLER(ID_COLUMN_RESET, OnResetColumns)
		COMMAND_ID_HANDLER(ID_VIEW_SELECTCOLUMNS, OnSelectColumns)
		NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnCustomDraw)
		CHAIN_MSG_MAP(CVirtualListView<CWslThreadsPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum class Column {
		Tid, Name, State, Cpu, CpuTime, UserTime, SystemTime, Priority, Nice, Policy, Processor, WaitChannel, StartTime,
		_Count
	};

	struct Row {
		WinSys::WslThread Thread;
		float Cpu{ -1 };		// -1: not known yet (the first details)
		int64_t StartTime{ 0 };	// FILETIME
		int NewTicks{ 0 }, ExitTicks{ 0 };
		bool Exited{ false };
	};
	// what's kept per thread between details
	struct State {
		uint64_t PrevTicks{ 0 };
		Row Last;
	};
	// a thread: its ID and start (an ID is reused)
	using Key = std::pair<uint32_t, uint64_t>;
	struct KeyHash {
		size_t operator()(Key const& k) const {
			return std::hash<uint64_t>()(((uint64_t)k.first << 40) ^ k.second);
		}
	};

	LRESULT OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSetFocus(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnEraseBkgnd(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnHideColumn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnResetColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSelectColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	// with no rows, why: no process, waiting for the helper, or the process exited
	void DrawStatus(HDC hdc) const;

	std::wstring GetText(Row const& row, Column column) const;
	// the rows that match the filter, sorted as the list is, with the selection kept (by TID)
	void ShowRows(uint32_t selected);
	bool Matches(Row const& row, std::vector<ColumnLayout::ShownColumn> const& columns) const;
	uint32_t GetSelectedTid() const;
	void SelectThread(uint32_t tid);
	std::vector<ColumnLayout::ShownColumn> GetShownColumns() const;
	void SetColumns(std::vector<ColumnLayout::ShownColumn> const& columns);

	CListViewCtrl m_List;
	CFilterBox m_Filter;	// above the list
	std::unordered_map<Key, State, KeyHash> m_Threads;	// the live ones and the exited ones still shown
	std::vector<Row> m_Rows;	// the matching ones, in display order
	uint64_t m_PrevTotalTicks{ 0 };
	uint32_t m_ClockTicks{ 100 };
	bool m_Loaded{ false };	// details came: later threads are new
	Status m_Status{ Status::NoProcess };
	int m_MenuColumn{ -1 };
};
