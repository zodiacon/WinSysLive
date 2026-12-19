#pragma once

#include <ResizablePropertySheet.h>
#include <IconPropertySheet.h>
#include <thread>
#include <WinSys/Wsl.h>
#include "SectionList.h"
#include "WslDistroHistory.h"
#include "PerfPages.h"
#include "WslCgroupsPage.h"
#include "resource.h"

//
// What a distribution's property sheet starts with, copied from the WSL tab on the UI thread
//
struct WslDistroProperties {
	WinSys::WslDistro Distro;
	bool Running{ false };
	// the WSL tab's last frame's numbers for a running one (0: none)
	int Processes{ 0 };
	uint32_t Threads{ 0 };
	// the WSL view, which a page's Go to Process posts WM_WSL_GOTO_PROCESS to
	HWND View{ nullptr };
	// the WSL tab's samples of it (none if it hasn't run since the tab opened), and their interval
	std::shared_ptr<WslDistroHistory> History;
	int UpdateInterval{ 1000 };
};

// wParam: the PID; lParam: a new std::wstring with the distribution's name, the receiver's to delete
constexpr UINT WM_WSL_GOTO_PROCESS = WM_APP + 0x1E5;

//
// The General page of a distribution's sheet: its registry entry (WSL version, location, disk image and its size, the
// default user, WSL's flags), what's inside a running one (release, kernel, init, processors, memory, the root file
// system's use, read once by WinSys WslDistros::GetDetails on a thread: asking a stopped one would start it), its
// /etc/wsl.conf and the user's .wslconfig, which every distribution shares; Refresh reads them again, Copy All copies
// the list.
//
class CWslDistroPage : public CPropertyPageImpl<CWslDistroPage> {
public:
	// an empty page: the controls are made here
	enum { IDD = IDD_PROC_THREADS };

	explicit CWslDistroPage(WslDistroProperties const& props);

	BEGIN_MSG_MAP(CWslDistroPage)
		REFLECT_SECTION_LIST(m_List)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_DETAILS, OnDetails)
		COMMAND_ID_HANDLER(IdRefresh, OnRefresh)
		COMMAND_ID_HANDLER(IdCopy, OnCopy)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslDistroPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdList = 100, IdStatus, IdRefresh, IdCopy };
	static constexpr UINT WM_DETAILS = WM_APP + 1;	// lParam: a new DetailsResult, the receiver's to delete

	struct DetailsResult {
		bool Ok{ false };
		WinSys::WslDistroDetails Details;
		std::wstring Error;
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);
	LRESULT OnDetails(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	// reads the details on a thread (a running distribution's), and .wslconfig and the disk image's size here
	void Read();
	void Fill();

	WslDistroProperties m_Props;
	std::optional<WinSys::WslDistroDetails> m_Details;
	std::optional<std::wstring> m_WslConfig;
	uint64_t m_ImageSize{ 0 };
	bool m_Reading{ false };
	std::jthread m_Reader;
	CSectionList m_List;
	CStatic m_Status;
	CButton m_Refresh, m_Copy;
};

//
// The Services page of a distribution's sheet: systemd's service units in a running distribution (WinSys
// WslDistros::GetUnits, read on a thread when the page is first shown and by Refresh): the loaded ones and the installed
// ones that aren't, with their state, startup, main process, memory, tasks, start time and unit file; failed ones in
// red, inactive ones muted; Hide Inactive leaves the active, failed and changing ones. Start, Stop and Restart (asked
// first) run systemctl as root on a thread, then read again; Go to Process selects the main process in the WSL tab.
//
class CWslUnitsPage : public CPropertyPageImpl<CWslUnitsPage> {
public:
	enum { IDD = IDD_PROC_THREADS };

	explicit CWslUnitsPage(WslDistroProperties const& props);

	BOOL OnSetActive();

	BEGIN_MSG_MAP(CWslUnitsPage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_UNITS, OnUnits)
		MESSAGE_HANDLER(WM_ACTION_DONE, OnActionDone)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		COMMAND_ID_HANDLER(IdStart, OnAction)
		COMMAND_ID_HANDLER(IdStop, OnAction)
		COMMAND_ID_HANDLER(IdRestart, OnAction)
		COMMAND_ID_HANDLER(IdRefresh, OnRefresh)
		COMMAND_ID_HANDLER(IdHideInactive, OnHideInactive)
		NOTIFY_HANDLER(IdList, LVN_GETDISPINFO, OnGetDispInfo)
		NOTIFY_HANDLER(IdList, LVN_COLUMNCLICK, OnColumnClick)
		NOTIFY_HANDLER(IdList, LVN_ITEMCHANGED, OnItemChanged)
		NOTIFY_HANDLER(IdList, NM_DBLCLK, OnDoubleClick)
		NOTIFY_HANDLER(IdList, NM_CUSTOMDRAW, OnCustomDraw)
		NOTIFY_HANDLER(IdList, LVN_KEYDOWN, OnListKeyDown)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslUnitsPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdList = 100, IdStatus, IdHideInactive, IdStart, IdStop, IdRestart, IdRefresh };
	enum class Column { Name, State, Startup, MainPid, Memory, Tasks, Description, Started, Path, Count };
	static constexpr UINT WM_UNITS = WM_APP + 1;		// lParam: a new UnitsResult, the receiver's to delete
	static constexpr UINT WM_ACTION_DONE = WM_APP + 2;	// lParam: a new ActionResult, the receiver's to delete

	struct UnitsResult {
		bool Ok{ false };
		std::vector<WinSys::WslUnit> Units;
		std::wstring Error;
	};
	struct ActionResult {
		std::wstring What, Error;
		bool Ok{ false };
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);
	LRESULT OnUnits(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnActionDone(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnAction(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnHideInactive(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnColumnClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnListKeyDown(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);

	void Read();
	// the units shown (Hide Inactive), sorted, the selection kept by name
	void Fill();
	void UpdateButtons();
	void RunAction(WinSys::WslUnitAction action);
	void GoToProcess();
	void Copy();
	[[nodiscard]] WinSys::WslUnit const* GetSelected() const;
	[[nodiscard]] std::wstring GetText(WinSys::WslUnit const& unit, Column column) const;
	[[nodiscard]] static bool IsInactive(WinSys::WslUnit const& unit);

	WslDistroProperties m_Props;
	std::vector<WinSys::WslUnit> m_Units;
	std::vector<size_t> m_Shown;	// indices in m_Units, in the list's order
	Column m_SortColumn{ Column::Name };
	bool m_SortAscending{ true };
	bool m_Read{ false }, m_Reading{ false }, m_Busy{ false };
	std::jthread m_Reader, m_Worker;
	CListViewCtrl m_List;
	CStatic m_Status;
	CButton m_HideInactive, m_Start, m_Stop, m_Restart, m_Refresh;
};

//
// The Performance page of a distribution's sheet: graphs of its CPU (of the WSL 2 VM's processors), its processes'
// resident memory, its process count and the VM's memory in use (which all distributions share), from the samples the
// WSL tab takes of it each frame (WslDistroHistory, shared with the tab and read under its lock on a timer), so they
// start with its recent history; the latest values in a line below. A stopped distribution leaves a gap.
//
class CWslPerformancePage : public CPropertyPageImpl<CWslPerformancePage> {
public:
	enum { IDD = IDD_PROC_THREADS };

	explicit CWslPerformancePage(WslDistroProperties const& props);

	BEGIN_MSG_MAP(CWslPerformancePage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_TIMER, OnTimer)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslPerformancePage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdText = 100, TimerId = 1 };

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnTimer(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);

	// the samples the tab took since the last time
	void Take();
	void Layout(int cx, int cy);

	WslDistroProperties m_Props;
	uint64_t m_Count{ 0 };	// the history's samples taken
	GraphCtrl::CGraphControl m_Cpu, m_Memory, m_Processes, m_Vm;
	CStatic m_Text;
};

class CWslDistroSheet :
	public CIconPropertySheetImpl<CWslDistroSheet, CResizablePropertySheetImpl<CWslDistroSheet>> {
	using BaseSheet = CIconPropertySheetImpl<CWslDistroSheet, CResizablePropertySheetImpl<CWslDistroSheet>>;
public:
	explicit CWslDistroSheet(WslDistroProperties props);

	void OnSheetInitialized();

	BEGIN_MSG_MAP(CWslDistroSheet)
		CHAIN_MSG_MAP(BaseSheet)
	END_MSG_MAP()

private:
	WslDistroProperties m_Props;
	std::wstring m_Title;
	CIcon m_Icon, m_SmallIcon;
	std::unique_ptr<CWslDistroPage> m_General;
	std::unique_ptr<CWslUnitsPage> m_Units;
	std::unique_ptr<CWslPerformancePage> m_Performance;
	std::unique_ptr<CWslCgroupsPage> m_Cgroups;
};

// opens the sheet on a thread of its own (SheetThread, as the process sheets)
void ShowWslDistroProperties(WslDistroProperties props);
