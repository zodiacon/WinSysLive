#pragma once

#include <ResizablePropertySheet.h>
#include <IconPropertySheet.h>
#include <VirtualListView.h>
#include <functional>
#include <WinSys/Wsl.h>
#include "WslFilesPage.h"
#include "WslModulesPage.h"
#include "WslThreadsPage.h"
#include "WslEnvironmentPage.h"
#include "WslMemoryPage.h"
#include "WslNetworkPage.h"
#include "resource.h"

//
// What a Linux process's property sheet starts with: copied from the WSL tab's row on the UI thread, as the sheet runs on
// a thread of its own. The sheet reads everything else from a helper of its own.
//
struct WslProcessProperties {
	std::wstring Distro;
	WinSys::WslProcess Process;	// as the tree had it
	std::wstring ParentName;	// empty if the parent isn't running
	int64_t StartTime{ 0 };		// FILETIME
	uint32_t ClockTicks{ 100 };	// the distribution's ticks a second
	// settings, which belong to the UI thread
	std::wstring FileColumns, ModuleColumns, ThreadColumns, EnvironmentColumns, MemoryColumns, NetworkColumns;
	int UpdateInterval{ 1000 };
};

//
// The General page: the process's identity, scheduling, CPU and memory, in one list with a section per kind, as the
// Windows sheet's Statistics page has it, updated with every frame; Terminate and Kill (as root, after a confirmation).
// Once the process is gone, its last values stay.
//
class CWslGeneralPage :
	public CPropertyPageImpl<CWslGeneralPage>,
	public CVirtualListView<CWslGeneralPage> {
public:
	// an empty page: the controls are made here
	enum { IDD = IDD_PROC_THREADS };

	explicit CWslGeneralPage(WslProcessProperties const& props);

	// the process as the last frame had it; cpu: its share of the VM's processors since the previous frame (-1: not yet)
	void Update(WinSys::WslProcess const& process, std::wstring const& parentName, float cpu);
	void SetExited();

	// CVirtualListView
	CString GetColumnText(HWND, int row, int col) const;
	void DoSort(SortInfo const*) {}

	BEGIN_MSG_MAP(CWslGeneralPage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		COMMAND_ID_HANDLER(IdTerminate, OnSignal)
		COMMAND_ID_HANDLER(IdKill, OnSignal)
		COMMAND_ID_HANDLER(IdCopy, OnCopy)
		NOTIFY_HANDLER(IdList, NM_CUSTOMDRAW, OnCustomDraw)
		NOTIFY_HANDLER(IdList, LVN_KEYDOWN, OnListKeyDown)
		CHAIN_MSG_MAP(CVirtualListView<CWslGeneralPage>)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslGeneralPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdList = 100, IdStatus, IdTerminate, IdKill, IdCopy };

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSignal(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnListKeyDown(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);

	struct Row {
		std::wstring Name, Value;
		bool Header{ false };
	};
	// the rows from the process's values
	void Fill();

	WslProcessProperties const& m_Props;
	WinSys::WslProcess m_Process;
	std::wstring m_ParentName;
	float m_Cpu{ -1 };
	bool m_Exited{ false };
	std::vector<Row> m_Rows;
	CListViewCtrl m_List;
	CStatic m_Status;
	CButton m_Terminate, m_Kill, m_Copy;
	CFont m_BoldFont;
	HFONT m_BoldFrom{ nullptr };	// the list's font the bold one is made from
};

//
// The list pages: Environment, Memory and Network (CWslEnvironmentPage, CWslMemoryPage, CWslNetworkPage), and the WSL
// tab's lower pane's File Descriptors, Modules and Threads (CWslFilesPage, CWslModulesPage, CWslThreadsPage), on the
// sheet's thread, with the column layouts copied into WslProcessProperties (changes to them
// aren't saved). Activating one asks the sheet for its details at once.
//
template<typename TPage>
class CWslSheetListPage : public CPropertyPageImpl<CWslSheetListPage<TPage>> {
public:
	// an empty page, titled here
	enum { IDD = IDD_PROC_THREADS };

	CWslSheetListPage(PCWSTR title, UINT icon, std::wstring const& columns, std::function<void()> activated)
		: m_Columns(columns), m_Activated(std::move(activated)) {
		this->m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
		this->m_psp.pszTitle = title;
		this->m_psp.pszIcon = MAKEINTRESOURCE(icon);
	}

	// created when first activated: the sheet's details go to it from then on
	[[nodiscard]] TPage* GetPage() {
		return m_Page.IsWindow() ? &m_Page : nullptr;
	}

	// the process is gone: a page that never got its details says so (one that did keeps its rows)
	void SetExited() {
		m_Exited = true;
		if (m_Page.IsWindow() && m_Page.IsEmpty())
			m_Page.Clear(WslPageStatus::Gone);
	}

	// CPropertyPageImpl (_WTL_NEW_PAGE_NOTIFY_HANDLERS, WTL's default): 0 allows the activation
	int OnSetActive() {
		if (m_Activated)
			m_Activated();
		return 0;
	}

	BEGIN_MSG_MAP(CWslSheetListPage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslSheetListPage<TPage>>)
	END_MSG_MAP()

private:
	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
		m_Page.UseColumns(m_Columns);
		// a control parent, so the dialog manager tabs into its filter and list
		m_Page.Create(this->m_hWnd, this->rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, WS_EX_CONTROLPARENT);
		m_Page.Clear(m_Exited ? WslPageStatus::Gone : WslPageStatus::Waiting);
		// the page's WM_SIZE came before the list was made, and another comes only if the sheet's size changes
		CRect rc;
		this->GetClientRect(&rc);
		BOOL handled;
		OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
		return TRUE;
	}

	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
		if (m_Page) {
			// the other pages' margin
			CRect margin(0, 0, 7, 7);
			this->MapDialogRect(&margin);
			m_Page.MoveWindow(margin.right, margin.bottom, (std::max)(0, int(GET_X_LPARAM(lParam) - 2 * margin.right)),
				(std::max)(0, int(GET_Y_LPARAM(lParam) - 2 * margin.bottom)));
		}
		return 0;
	}

	std::wstring const& m_Columns;
	std::function<void()> m_Activated;
	TPage m_Page;
	bool m_Exited{ false };
};

//
// A Linux process's properties (the WSL tab's Properties): a modeless, resizable property sheet with tab icons, on a
// thread of its own (SheetThread), as the Windows sheet. It runs a helper of its own in the distribution, as root
// (WinSys WslProcessMonitor), asks it for a frame every UpdateInterval with the process's details for the active page
// (and its threads, whose main thread's start tells a reused PID), and feeds the pages. When the process exits (or the
// distribution stops), the helper stops and the pages keep their last rows.
//
class CWslProcessSheet :
	public CIconPropertySheetImpl<CWslProcessSheet, CResizablePropertySheetImpl<CWslProcessSheet>> {
	using BaseSheet = CIconPropertySheetImpl<CWslProcessSheet, CResizablePropertySheetImpl<CWslProcessSheet>>;
public:
	explicit CWslProcessSheet(WslProcessProperties props);

	void OnSheetInitialized();

	BEGIN_MSG_MAP(CWslProcessSheet)
		MESSAGE_HANDLER(WM_TIMER, OnTimer)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		CHAIN_MSG_MAP(BaseSheet)
	END_MSG_MAP()

private:
	LRESULT OnTimer(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);

	// a frame that came goes to the pages; the next is asked for when the interval is up
	void Poll();
	void Apply(WinSys::WslFrame const& frame);
	// asks the helper for a frame with the details the active page needs
	void Request();
	[[nodiscard]] WinSys::WslDetailKind GetWantedKinds() const;
	// the process is gone (or the distribution stopped): the helper stops, the pages keep what they show
	void SetExited();

	WslProcessProperties m_Props;
	std::wstring m_Title;
	CIcon m_Icon, m_SmallIcon;
	WinSys::WslProcessMonitor m_Monitor;
	uint64_t m_PrevTotalTicks{ 0 }, m_PrevTicks{ 0 };
	bool m_Pending{ false };	// a frame was asked for and hasn't come
	ULONGLONG m_LastRequest{ 0 };
	bool m_Exited{ false };
	std::unique_ptr<CWslGeneralPage> m_General;
	std::unique_ptr<CWslSheetListPage<CWslEnvironmentPage>> m_Environment;
	std::unique_ptr<CWslSheetListPage<CWslMemoryPage>> m_Memory;
	std::unique_ptr<CWslSheetListPage<CWslThreadsPage>> m_Threads;
	std::unique_ptr<CWslSheetListPage<CWslModulesPage>> m_Modules;
	std::unique_ptr<CWslSheetListPage<CWslFilesPage>> m_Files;
	std::unique_ptr<CWslSheetListPage<CWslNetworkPage>> m_Network;
};

// opens the sheet on a new thread, which ends when the sheet is closed
void ShowWslProcessProperties(WslProcessProperties props);
