#pragma once

#include <thread>
#include <unordered_set>
#include <TreeListView/include/TreeListView.h>
#include <WinSys/Wsl.h>
#include "resource.h"

struct WslDistroProperties;

//
// The Control Groups page of a distribution's sheet: the cgroup v2 hierarchy a running distribution sees (WinSys
// WslDistros::GetCgroups, read on a thread when the page is first shown and by Refresh, which keeps the selection and
// the collapsed groups) in a tree from its root, with each group's own processes under it (Show Processes): the
// processes in it and below, tasks, memory, CPU time and limits. Groups without processes are muted. A double click on
// a process, or Go to Process, selects it in the WSL tab.
//
class CWslCgroupsPage : public CPropertyPageImpl<CWslCgroupsPage> {
public:
	// an empty page: the controls are made here
	enum { IDD = IDD_PROC_THREADS };

	explicit CWslCgroupsPage(WslDistroProperties const& props);

	// CPropertyPageImpl (_WTL_NEW_PAGE_NOTIFY_HANDLERS, WTL's default): 0 allows the activation
	int OnSetActive();

	BEGIN_MSG_MAP(CWslCgroupsPage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_CGROUPS, OnCgroups)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		COMMAND_ID_HANDLER(IdShowProcesses, OnShowProcesses)
		COMMAND_ID_HANDLER(IdGoTo, OnGoTo)
		COMMAND_ID_HANDLER(IdRefresh, OnRefresh)
		NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnCustomDraw)
		NOTIFY_CODE_HANDLER(NM_RCLICK, OnRightClick)
		NOTIFY_CODE_HANDLER(TLVN_GETDISPINFO, OnGetDispInfo)
		NOTIFY_CODE_HANDLER(TLVN_SELCHANGED, OnSelChanged)
		NOTIFY_CODE_HANDLER(TLVN_ACTIVATE, OnActivate)
		NOTIFY_CODE_HANDLER(TLVN_SORT, OnSort)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslCgroupsPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdTree = 100, IdStatus, IdShowProcesses, IdGoTo, IdRefresh };
	enum class Column { Name, Pid, Processes, Tasks, Memory, MemoryLimit, PeakMemory, Swap, CpuTime, CpuWeight, CpuLimit, TaskLimit, State, Controllers, _Count };
	static constexpr UINT WM_CGROUPS = WM_APP + 1;	// lParam: a new CgroupsResult, the receiver's to delete

	struct CgroupsResult {
		bool Ok{ false };
		std::vector<WinSys::WslCgroupNode> Groups;
		std::wstring Error;
	};
	// a group, or a process of one
	struct Row {
		size_t Group{ 0 };
		int Process{ -1 };	// index in the group's
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);
	LRESULT OnCgroups(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);
	LRESULT OnShowProcesses(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& bHandled);
	LRESULT OnRightClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& bHandled);
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnSelChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnActivate(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnSort(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);

	void Read();
	// the tree from m_Groups and m_Rows, the selection and the collapsed groups kept (by path)
	void Fill(std::vector<WinSys::WslCgroupNode> groups);
	void Sort();
	static int CALLBACK CompareItems(HTLITEM h1, HTLITEM h2, LPARAM lParam);
	void UpdateButtons();
	void GoToProcess();
	void ShowMenu(POINT pt);
	[[nodiscard]] Row const* GetRow(HTLITEM item) const;
	// the selected process; nullptr if it's a group or nothing is
	[[nodiscard]] WinSys::WslCgroupProcess const* GetSelectedProcess() const;
	[[nodiscard]] std::wstring GetText(Row const& row, Column column) const;

	WslDistroProperties const& m_Props;
	std::vector<WinSys::WslCgroupNode> m_Groups;
	std::vector<Row> m_Rows;	// the items' data are indices here
	int m_SortColumn{ 0 };
	bool m_SortAscending{ true };
	bool m_Read{ false }, m_Reading{ false };
	std::jthread m_Reader;
	CImageListManaged m_Images;
	CTreeListViewCtrl m_Tree;
	CStatic m_Status;
	CButton m_ShowProcesses, m_GoTo, m_Refresh;
};
