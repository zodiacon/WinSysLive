#pragma once

#include "resource.h"
#include "DpiLayout.h"
#include <WinSys/Wsl.h>
#include <thread>
#include <unordered_set>

//
// The WSL tab's Ports: a modal, resizable dialog with the TCP and UDP sockets of the running distributions (WinSys
// WslDistros::GetPorts, every distribution read on a thread of the dialog's own), each with the process holding it
// (a socket held by none of them once, without a distribution: WSL 2's distributions share one network), and how a
// Linux listener is reached from Windows (From Windows): the localhost forwarding of wslrelay.exe, whose listeners
// (WinSys ConnectionInfo) are on the same port, portproxy rules connecting to its port (WslDistros::GetPortProxies), or
// mirrored networking (.wslconfig's networkingMode). Listening Only (on at first) leaves the TCP listeners and the
// unconnected UDP sockets. Go to Process (or a double click) ends the dialog with the socket's process, which the tab
// selects (GetTarget); Copy (Ctrl+C) copies the selected row, or all of them; Refresh (F5) reads again.
//
class CWslPortsDlg :
	public CDialogImpl<CWslPortsDlg>,
	public CDialogResize<CWslPortsDlg>,
	public CDpiDialogResize<CWslPortsDlg> {
public:
	enum { IDD = IDD_WSL_PORTS };

	// distros: the running ones; relays: wslrelay.exe's PIDs, from the frame's snapshot
	CWslPortsDlg(std::vector<std::wstring> distros, std::unordered_set<uint32_t> relays);

	struct Target {
		std::wstring Distro;
		uint32_t Pid{ 0 };
	};
	[[nodiscard]] std::optional<Target> const& GetTarget() const {
		return m_Target;
	}

	BEGIN_DLGRESIZE_MAP(CWslPortsDlg)
		DLGRESIZE_CONTROL(IDC_WP_LIST, DLSZ_SIZE_X | DLSZ_SIZE_Y)
		DLGRESIZE_CONTROL(IDC_WP_LISTENING, DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_WP_STATUS, DLSZ_SIZE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_WP_GOTO, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_WP_COPY, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_WP_REFRESH, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDCANCEL, DLSZ_MOVE_X | DLSZ_MOVE_Y)
	END_DLGRESIZE_MAP()

	BEGIN_MSG_MAP(CWslPortsDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_PORTS, OnPorts)
		COMMAND_ID_HANDLER(IDC_WP_GOTO, OnGoTo)
		COMMAND_ID_HANDLER(IDC_WP_COPY, OnCopy)
		COMMAND_ID_HANDLER(IDC_WP_REFRESH, OnRefresh)
		COMMAND_ID_HANDLER(IDC_WP_LISTENING, OnListening)
		COMMAND_ID_HANDLER(IDCANCEL, OnClose)
		NOTIFY_HANDLER(IDC_WP_LIST, LVN_GETDISPINFO, OnGetDispInfo)
		NOTIFY_HANDLER(IDC_WP_LIST, LVN_COLUMNCLICK, OnColumnClick)
		NOTIFY_HANDLER(IDC_WP_LIST, LVN_ITEMCHANGED, OnItemChanged)
		NOTIFY_HANDLER(IDC_WP_LIST, NM_DBLCLK, OnDoubleClick)
		NOTIFY_HANDLER(IDC_WP_LIST, LVN_KEYDOWN, OnListKeyDown)
		CHAIN_MSG_MAP(CDpiDialogResize<CWslPortsDlg>)
		CHAIN_MSG_MAP(CDialogResize<CWslPortsDlg>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	static constexpr UINT WM_PORTS = WM_APP + 1;	// wParam: the read's ID; lParam: a new ReadResult, the receiver's to delete
	enum class Column { Distro, Pid, Process, Protocol, State, LocalAddress, LocalPort, RemoteAddress, RemotePort, FromWindows, Count };

	struct Row {
		std::wstring Distro;	// empty: no process of a running distribution holds it
		WinSys::WslPort Port;
		std::wstring FromWindows;
	};
	struct ReadResult {
		std::vector<Row> Rows;
		std::wstring Errors;
		bool Mirrored{ false };
		bool Relaying{ false };	// wslrelay.exe listens for something
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnPorts(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnListening(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnClose(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnColumnClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnListKeyDown(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);

	void Read();
	// on the reading thread: the distributions' ports merged, and what Windows forwards to them
	static std::unique_ptr<ReadResult> ReadAll(std::vector<std::wstring> const& distros, std::unordered_set<uint32_t> const& relays);
	void Fill();
	void UpdateButtons();
	[[nodiscard]] Row const* GetSelected() const;
	[[nodiscard]] std::wstring GetText(Row const& row, Column column) const;
	[[nodiscard]] std::wstring RowText(Row const& row) const;
	[[nodiscard]] static bool IsListener(WinSys::WslSocket const& s);

	std::vector<std::wstring> m_Distros;
	std::unordered_set<uint32_t> m_Relays;
	std::vector<Row> m_Rows;
	std::vector<size_t> m_Shown;
	Column m_SortColumn{ Column::LocalPort };
	bool m_SortAscending{ true };
	std::optional<Target> m_Target;
	int m_ReadId{ 0 };
	bool m_Reading{ false };
	std::wstring m_Summary;
	CListViewCtrl m_List;
	CButton m_Listening;
};
