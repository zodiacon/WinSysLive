#pragma once

#include "resource.h"
#include "DpiLayout.h"
#include "SignatureVerifier.h"
#include "ObjectSecurity.h"
#include <WinSys/Com.h>
#include <mutex>
#include <span>

//
// System > COM Registration: a modal, resizable dialog, in four tabs over one virtual list, whose columns, sorting and
// selection each tab keeps. The registry is read on a detached thread that shares only a LoadState with the dialog
// (WinSys ComRegistry): the classes first, shown at once, then the rest (some 60,000 interfaces, a second or two).
// - Classes (EnumClasses: the 64-bit and the 32-bit views, the machine's and the user's, and the packaged ones; about
//   14,000): name, CLSID, ProgID, where it runs (in-process, local server, surrogate, service, handler: the row's icon),
//   the server as registered, threading model, app ID and its name, service, Run As, the server's signature (verified as
//   the rows are shown, on SignatureVerifier's thread), TreatAs and Elevation (auto-approved: without a prompt).
//   Red: a machine-wide class's server a standard user can replace, or (missing) create; a scriptlet (scrobj.dll's
//   ScriptletURL); a local server that runs an interpreter (rundll32 of a DLL outside Windows, powershell, cmd,
//   mshta...); a signature that doesn't verify; a TreatAs to a per-user class or one users can replace. Orange: a user's
//   class over the machine's, or one the user's ProgIDs point at instead of the machine's choice; yellow: another of the
//   user's (per-user classes are a known way to hijack a class); gray text: a missing server nobody but an administrator
//   could put back (a leftover).
// - Interfaces (EnumInterfaces, both views and the packaged ones): the proxy/stub class that marshals it with its name
//   and DLL (from the classes read), the method count, the type library. Red: a machine-wide interface whose proxy/stub is
//   a per-user class or has a DLL a standard user can replace; orange and yellow as for the classes; gray: a proxy/stub
//   that isn't registered or whose DLL is missing, or a type library that isn't registered for an interface the
//   universal marshaler needs it for.
// - Type Libraries (EnumTypeLibs, a version and locale each; the views share them, so 32-bit View is off): the 64-bit
//   and the 32-bit file, flags, help folder, interop assembly. Red: a moniker instead of a file (loading the library runs
//   it: a known hijack) or a machine-wide library's file a standard user can replace; gray: a missing file.
// - App IDs (EnumAppIds, shared by the views too): as the DCOM dialog's tab, with its concerns (ComAppIdConcern.h).
// Every tab has the Concern column (why a row stands out), where it's registered, the package if any and the key's last
// write. Local Machine and Current User (both on at first: HKCR, the user's over the machine's) choose the hives, one
// alone showing its own registrations (the machine's that a user's hides too); 32-bit View (on at first) the 32-bit
// view's; Suspicious Only the colored rows and, of the classes, the unsigned. The filter matches the names, IDs and
// files; any column sorts, numbers and times as such. The context menu: Open File Location, Open in Registry Editor,
// Launch Permissions and Access Permissions (a class's app ID's, or an app ID's, or the machine's defaults, read-only in
// the ACL editor), Copy (the selected rows, or all shown) and Copy <the ID>. Save... writes the rows shown as CSV or
// tab-separated text (ListExport); Ctrl+F from any control goes to the filter box.
//
class CComRegistrationDlg :
	public CDialogImpl<CComRegistrationDlg>,
	public CDialogResize<CComRegistrationDlg>,
	public CDpiDialogResize<CComRegistrationDlg> {
public:
	enum { IDD = IDD_COMREGISTRATION };
	static constexpr UINT WM_COMREG_READ = WM_APP + 0x1E4;
	static constexpr UINT WM_COMREG_SIGNED = WM_APP + 0x1E5;

	BEGIN_DLGRESIZE_MAP(CComRegistrationDlg)
		DLGRESIZE_CONTROL(IDC_CR_TABS, DLSZ_SIZE_X | DLSZ_SIZE_Y)
		DLGRESIZE_CONTROL(IDC_CR_FILTER, DLSZ_SIZE_X)
		DLGRESIZE_CONTROL(IDC_CR_MACHINE, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_CR_USER, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_CR_32BIT, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_CR_SUSPICIOUS, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_CR_LIST, DLSZ_SIZE_X | DLSZ_SIZE_Y)
		DLGRESIZE_CONTROL(IDC_CR_STATUS, DLSZ_SIZE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_CR_SAVE, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_CR_REFRESH, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_CR_COPY, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDCANCEL, DLSZ_MOVE_X | DLSZ_MOVE_Y)
	END_DLGRESIZE_MAP()

	BEGIN_MSG_MAP(CComRegistrationDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_COMREG_READ, OnRead)
		MESSAGE_HANDLER(WM_COMREG_SIGNED, OnSigned)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		MESSAGE_HANDLER(WM_DPICHANGED, OnDpiChanged)
		COMMAND_HANDLER(IDC_CR_FILTER, EN_CHANGE, OnFilterChanged)
		COMMAND_ID_HANDLER(IDC_CR_MACHINE, OnFilterChanged)
		COMMAND_ID_HANDLER(IDC_CR_USER, OnFilterChanged)
		COMMAND_ID_HANDLER(IDC_CR_32BIT, OnFilterChanged)
		COMMAND_ID_HANDLER(IDC_CR_SUSPICIOUS, OnFilterChanged)
		NOTIFY_HANDLER(IDC_CR_TABS, TCN_SELCHANGE, OnTabChanged)
		NOTIFY_HANDLER(IDC_CR_LIST, LVN_GETDISPINFO, OnGetDispInfo)
		NOTIFY_HANDLER(IDC_CR_LIST, LVN_COLUMNCLICK, OnColumnClick)
		NOTIFY_HANDLER(IDC_CR_LIST, NM_CUSTOMDRAW, OnCustomDraw)
		NOTIFY_HANDLER(IDC_CR_LIST, NM_DBLCLK, OnDoubleClick)
		COMMAND_ID_HANDLER(IDC_CR_REFRESH, OnRefresh)
		COMMAND_ID_HANDLER(IDC_CR_COPY, OnCopy)
		COMMAND_ID_HANDLER(IDC_CR_SAVE, OnSave)
		COMMAND_ID_HANDLER(ID_COMREG_OPENLOCATION, OnOpenLocation)
		COMMAND_ID_HANDLER(ID_COMREG_OPENKEY, OnOpenKey)
		COMMAND_ID_HANDLER(ID_COMREG_LAUNCHPERMISSIONS, OnPermissions)
		COMMAND_ID_HANDLER(ID_COMREG_ACCESSPERMISSIONS, OnPermissions)
		COMMAND_ID_HANDLER(ID_COMREG_COPYCLSID, OnCopyId)
		COMMAND_ID_HANDLER(IDCANCEL, OnClose)
		CHAIN_MSG_MAP(CDpiDialogResize<CComRegistrationDlg>)
		CHAIN_MSG_MAP(CDialogResize<CComRegistrationDlg>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum class Tab { Classes, Interfaces, TypeLibs, AppIds, _Count };
	// each tab's columns, in the order of s_Columns' entries for it
	enum class Column { Name, Clsid, ProgId, Type, Concern, Server, Threading, AppId, AppName, Service, RunAs, Registered, View,
		Signature, Package, LastChanged, TreatAs, Elevation, _Count };
	enum class InterfaceColumn { Name, Iid, ProxyStub, ProxyName, ProxyFile, Methods, TypeLib, TypeLibName, Concern, Registered,
		View, Package, LastChanged, _Count };
	enum class TypeLibColumn { Name, LibId, Version, Locale, File64, File32, Concern, Flags, HelpDir, Interop, Registered, Package,
		LastChanged, _Count };
	enum class AppIdColumn { Name, AppId, RunAs, Service, Surrogate, Authentication, Launch, Access, Classes, Executables,
		RemoteServer, Concern, Registered, LastChanged, _Count };

	struct ColumnInfo {
		PCWSTR Name;
		int Width;	// at 96 DPI
		bool Number{ false };	// right-aligned, the largest first on the first click
	};

	// what a tab keeps while another is shown
	struct TabState {
		int SortColumn{ 0 };
		bool SortAscending{ true };
		std::wstring Selected;		// the focused row's key (KeyOf)
		std::vector<int> Widths;	// at 96 DPI; empty: the defaults
		std::vector<int> Order;
	};

	struct LoadState {
		std::mutex Lock;
		std::vector<WinSys::ComClassRegistration> Classes;
		std::vector<WinSys::ComInterfaceRegistration> Interfaces;
		std::vector<WinSys::ComTypeLibRegistration> TypeLibs;
		std::vector<WinSys::ComAppIdRegistration> AppIds;
		bool ClassesRead{ false }, Done{ false };
	};

	// what makes a row stand out (its color, and Suspicious Only): a user's class (yellow), one over the machine's
	// (orange), a missing server no standard user can create (a leftover: gray text), and red for what someone
	// could exploit or that runs other code: a server a standard user can replace or plant, a signature that doesn't
	// verify, a scriptlet, an interpreter (but rundll32 of a Windows DLL)
	enum class Concern { None, Stale, PerUser, Override, Danger };	// a row has the worst of its reasons'

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	// the modal loop's messages (WH_MSGFILTER, MSGF_DIALOGBOX): Ctrl+F from any control goes to the filter box
	static LRESULT CALLBACK MessageFilter(int code, WPARAM wParam, LPARAM lParam);
	LRESULT OnRead(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSigned(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDpiChanged(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnTabChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnColumnClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSave(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnOpenLocation(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnOpenKey(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnPermissions(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopyId(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnClose(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	void Load();
	// the rows' icons at the dialog's DPI: a DLL (in-process, surrogate, handler), a local server, a service, an object
	// (the others)
	void CreateImages();
	// the row's icon in the image list
	static int ImageOf(WinSys::ComServerType type);
	int ImageOf(int index) const;
	static std::span<ColumnInfo const> ColumnsOf(Tab tab);
	// the current tab's columns in the list, with the widths and order it was left with; SaveColumns keeps them
	void InitColumns();
	void SaveColumns();
	// 32-bit View and the filter's cue, for the current tab
	void UpdateControls();
	// the rows: the current tab's registrations the filter and the check boxes allow, sorted; the one with the tab's
	// Selected key selected
	void ShowRows();
	void UpdateStatus();
	// the current tab's Selected key from the list (before its registrations or rows change)
	void KeepSelection();
	void Sort();

	// of the current tab, by an index into its registrations (m_Classes, m_Interfaces, m_TypeLibs, m_AppIds)
	int GetCount() const;
	// what tells the registration from the others (the ID, the view, the hive...)
	std::wstring KeyOf(int index) const;
	std::wstring IdOf(int index) const;
	std::wstring TextOf(int index, int column, bool verify = false);
	// a number, version or time column's value; nullopt if it has none (sorted last) or for a text column (isText)
	std::optional<int64_t> NumberOf(int index, int column, bool& isText) const;
	Concern ConcernOf(int index) const;
	// what the filter looks in, lowercase
	std::wstring FilterTextOf(int index) const;
	// the check boxes allow it
	bool IsShown(int index, bool machine, bool user, bool wow64, bool suspicious) const;
	// the file to open the location of; empty if there's none (or it's missing)
	std::wstring LocationOf(int index) const;
	// the key as the Registry Editor shows it
	std::wstring EditorPathOf(int index) const;

	// the column names, then the rows shown (selectedOnly: the selected ones), each in the header's order; the
	// signatures as known (none are queued for it)
	std::vector<std::vector<std::wstring>> GetExportRows(bool selectedOnly);
	// verify: queue the server's signature check if it isn't known (as a row is shown; not while sorting or copying)
	std::wstring GetText(WinSys::ComClassRegistration const& c, Column column, bool verify = false);
	std::wstring GetText(WinSys::ComInterfaceRegistration const& i, InterfaceColumn column) const;
	std::wstring GetText(WinSys::ComTypeLibRegistration const& t, TypeLibColumn column) const;
	std::wstring GetText(WinSys::ComAppIdRegistration const& a, AppIdColumn column) const;
	Concern GetConcern(WinSys::ComClassRegistration const& c) const;
	// the Concern column: why the row stands out, the reasons joined with "; "
	std::wstring GetConcernText(WinSys::ComClassRegistration const& c) const;
	// the others' color and, if asked for, reasons at once
	Concern GetConcern(WinSys::ComInterfaceRegistration const& i, std::wstring* text = nullptr) const;
	static Concern GetConcern(WinSys::ComTypeLibRegistration const& t, std::wstring* text = nullptr);
	static Concern GetConcern(WinSys::ComAppIdRegistration const& a, std::wstring* text = nullptr);
	// the server file to verify and to open: a bare DLL name in the view's system folder; empty if there's none
	static std::wstring FileOf(WinSys::ComClassRegistration const& c);
	// a file as the view's processes find it: a bare name in the system folder, the 32-bit view's System32 in SysWOW64
	static std::wstring InView(std::wstring const& file, bool wow64);
	// the selected row's index into the current tab's registrations, or -1
	int GetSelected() const;
	// the class a TreatAs or a proxy/stub names, as HKCR has it in the same view; null if it isn't registered
	WinSys::ComClassRegistration const* FindClass(std::wstring const& clsid, bool wow64) const;
	// an interface's type library (its version, else any); null if it isn't registered
	WinSys::ComTypeLibRegistration const* FindTypeLib(std::wstring const& libId, std::wstring const& version) const;

	CTabCtrl m_Tabs;
	CListViewCtrl m_List;
	CImageListManaged m_Images;	// the list's and the tabs', shared (destroyed with the dialog, or when replaced)
	std::vector<WinSys::ComClassRegistration> m_Classes;
	std::vector<WinSys::ComInterfaceRegistration> m_Interfaces;
	std::vector<WinSys::ComTypeLibRegistration> m_TypeLibs;
	std::vector<WinSys::ComAppIdRegistration> m_AppIds;
	Tab m_Tab{ Tab::Classes };	// the one shown
	TabState m_States[(int)Tab::_Count];
	bool m_ClassesRead{ false }, m_RestRead{ false };	// at least once
	std::vector<int> m_Rows;	// indexes into the current tab's registrations, as shown
	std::unordered_map<std::wstring, int> m_ByClsid;	// HKCR's classes by CLSID and view ("{...}|32"), for TreatAs and the proxies
	std::unordered_map<std::wstring, int> m_ByLibId;	// HKCR's type libraries by ID (the first) and by "{...}|version"
	std::unordered_map<std::wstring, int> m_ClassesByAppId;	// how many classes (a CLSID once) an app ID has
	std::shared_ptr<LoadState> m_Load;	// while reading
	SignatureVerifier m_Signatures;
	CAclDialogTheming m_AclTheming;
	HHOOK m_FilterHook{ nullptr };	// MessageFilter, while the dialog is up
	inline static thread_local CComRegistrationDlg* s_Current{ nullptr };
	std::wstring m_Filter;	// lowercase
};
