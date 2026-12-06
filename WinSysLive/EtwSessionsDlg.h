#pragma once

#include "resource.h"
#include "DpiLayout.h"
#include <WinSys/EtwSessions.h>
#include <functional>

//
// System > ETW Sessions: a modal, resizable dialog in two modes (Sessions and Providers, the radio buttons left of the
// filter; WinSys EtwSessions::Read gives both at once).
// Sessions: the running ETW sessions (name, mode, providers, buffers, events and buffers lost, log file) above the
// providers enabled in the selected one (name, or its GUID when TDH doesn't know it; level, keywords and the processes
// whose instances it enabled, named from the frame's snapshot). The filter keeps the sessions whose name, or one of whose
// providers' names or GUIDs, contains the text, and their matching providers (all of them when the session's name
// matched). The kernel's loggers take events by flags and list no providers; most sessions need administrator rights to
// be seen (the status line says so when none could be).
// Providers: every provider TDH knows (manifest and MOF) and every registered one (name or GUID, GUID, source, the
// processes that registered it, the sessions that enabled it, their names) above the selected provider's sessions
// (session, logger ID, level, keywords, the processes whose instances it enabled); the filter matches a provider's name
// or GUID, or the name of a session that enabled it, and Enabled Only keeps the providers some session enabled. A
// double click on one of its sessions goes to Sessions with that session selected.
// Both lists sort by any column (numbers as numbers); Refresh reads again, keeping the selection by name; Copy copies the
// list that last had the focus (its selected rows, or all shown).
// Stop Session (the button, or the session list's context menu; Sessions only) stops the selected session after a
// confirmation, which warns more for a session that isn't WinSysLive's (Windows and other programs rely on theirs). A
// "WinSysLive ..." session whose process (the number at its name's end) is gone, or is no longer WinSysLive, is orphaned
// (said in its name column): left by a WinSysLive that crashed or was killed, it holds one of the system's few sessions.
// Stop Orphaned stops them all (after a confirmation); it's enabled only when there are some.
//
class CEtwSessionsDlg :
	public CDialogImpl<CEtwSessionsDlg>,
	public CDialogResize<CEtwSessionsDlg>,
	public CDpiDialogResize<CEtwSessionsDlg> {
public:
	enum { IDD = IDD_ETWSESSIONS };

	// processName: a running process's image name by ID
	explicit CEtwSessionsDlg(std::function<std::wstring(uint32_t)> processName) : m_ProcessName(std::move(processName)) {}

	BEGIN_DLGRESIZE_MAP(CEtwSessionsDlg)
		// not a group: WTL's groups lay out along one axis (see the Logon Sessions dialog); the lower list keeps its height
		DLGRESIZE_CONTROL(IDC_ET_FILTER, DLSZ_SIZE_X)
		DLGRESIZE_CONTROL(IDC_ET_ENABLEDONLY, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_ET_SESSIONS, DLSZ_SIZE_X | DLSZ_SIZE_Y)
		DLGRESIZE_CONTROL(IDC_ET_PROVIDERS, DLSZ_SIZE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_ET_STATUS, DLSZ_SIZE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_ET_STOP, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_ET_STOPORPHANED, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_ET_REFRESH, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_ET_COPY, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDCANCEL, DLSZ_MOVE_X | DLSZ_MOVE_Y)
	END_DLGRESIZE_MAP()

	BEGIN_MSG_MAP(CEtwSessionsDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		NOTIFY_HANDLER(IDC_ET_SESSIONS, LVN_ITEMCHANGED, OnSessionChanged)
		NOTIFY_HANDLER(IDC_ET_PROVIDERS, NM_DBLCLK, OnLowerDoubleClick)
		NOTIFY_CODE_HANDLER(LVN_COLUMNCLICK, OnColumnClick)
		NOTIFY_CODE_HANDLER(NM_SETFOCUS, OnListFocus)
		COMMAND_HANDLER(IDC_ET_FILTER, EN_CHANGE, OnFilterChanged)
		COMMAND_ID_HANDLER(IDC_ET_BYSESSION, OnMode)
		COMMAND_ID_HANDLER(IDC_ET_BYPROVIDER, OnMode)
		COMMAND_ID_HANDLER(IDC_ET_ENABLEDONLY, OnEnabledOnly)
		COMMAND_ID_HANDLER(IDC_ET_REFRESH, OnRefresh)
		COMMAND_ID_HANDLER(IDC_ET_COPY, OnCopy)
		COMMAND_ID_HANDLER(IDC_ET_STOP, OnStop)
		COMMAND_ID_HANDLER(IDC_ET_STOPORPHANED, OnStopOrphaned)
		COMMAND_ID_HANDLER(IDCANCEL, OnClose)
		CHAIN_MSG_MAP(CDpiDialogResize<CEtwSessionsDlg>)
		CHAIN_MSG_MAP(CDialogResize<CEtwSessionsDlg>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	// a list's columns, rows and sorting
	struct Table {
		struct Column {
			PCWSTR Name;
			int Width;	// at 96 DPI
			bool Numeric{ false };
		};
		std::vector<Column> Columns;
		std::vector<std::vector<std::wstring>> Rows;	// cells
		std::vector<int> Shown;	// row indices in display order; the list's item data
		int SortColumn{ 0 };
		bool SortAscending{ true };
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnStop(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnStopOrphaned(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSessionChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	// Providers: a session of the provider's, selected in Sessions
	LRESULT OnLowerDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnColumnClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnListFocus(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnMode(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnEnabledOnly(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnClose(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	void Load();
	// the lists' columns for the mode, then their rows
	void SetMode(bool byProvider);
	// the upper list: the sessions or the providers the filter keeps, sorted, keeping the selection by its name
	void ShowUpper();
	// the lower list: the selected session's providers (those the filter keeps), or the selected provider's sessions
	void ShowLower();
	// selects the upper list's row whose first cell is the text (else the first); false if there's none
	bool SelectUpper(std::wstring const& text);
	Table& Upper() { return m_ByProvider ? m_ProvidersTable : m_SessionTable; }
	Table& Lower() { return m_ByProvider ? m_EnablesTable : m_ProviderTable; }
	static void InitColumns(CListViewCtrl& list, Table const& table);
	static void Fill(CListViewCtrl& list, Table& table);
	static void Sort(Table& table);
	bool ProviderMatches(WinSys::EtwSessionProvider const& p) const;
	bool ProviderMatches(WinSys::EtwProvider const& p) const;
	WinSys::EtwSession const* GetSelectedSession() const;
	WinSys::EtwProvider const* GetSelectedProvider() const;
	// processes by name and ID (the first six, then how many more)
	std::wstring PidsText(std::vector<uint32_t> const& pids) const;
	void UpdateStatus();

	std::function<std::wstring(uint32_t)> m_ProcessName;
	CListViewCtrl m_Sessions, m_Providers;	// the upper and lower lists (named for the Sessions mode)
	Table m_SessionTable, m_ProviderTable;	// Sessions: the sessions, the selected one's providers
	Table m_ProvidersTable, m_EnablesTable;	// Providers: the providers, the selected one's sessions
	bool m_ByProvider{ false };
	bool m_EnabledOnly{ false };
	std::vector<WinSys::EtwSession> m_All;	// the session table's rows are its indices, in order
	std::vector<WinSys::EtwProvider> m_AllProviders;	// the providers table's rows likewise
	std::vector<bool> m_Orphaned;	// by m_All's index
	std::wstring m_Result;	// the last stop's outcome, for the status line
	DWORD m_Error{ 0 };	// why the sessions couldn't be read
	std::wstring m_Filter;	// lowercase
	HWND m_CopyList{ nullptr };
	bool m_FillingSessions{ false };	// the selection changes while the upper list is filled aren't the user's
};
