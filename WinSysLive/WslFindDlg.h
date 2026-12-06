#pragma once

#include "resource.h"
#include "DpiLayout.h"
#include <WinSys/Wsl.h>
#include <thread>

//
// The WSL tab's Find Files: a modal, resizable dialog that searches the running distributions' Linux processes for a
// path: their descriptors' targets (open files, devices, "socket:[...]", "pipe:[...]") and the files in their maps
// (modules and mapped data files), case-insensitively, with WinSys WslDistros::FindFiles, one distribution after the
// other on a thread of the dialog's own, each one's results shown as it ends. Go to Process (or a double click) ends the
// dialog with the result's process, which the tab then selects (GetTarget). Copy (Ctrl+C) copies the selected result,
// or all of them.
//
class CWslFindDlg :
	public CDialogImpl<CWslFindDlg>,
	public CDialogResize<CWslFindDlg>,
	public CDpiDialogResize<CWslFindDlg> {
public:
	enum { IDD = IDD_WSL_FIND };

	// distros: the running ones; text: the box's (the last search's); selected: the distribution to search, else all
	CWslFindDlg(std::vector<std::wstring> distros, std::wstring text, std::wstring selected = {});
	// the text last searched for
	[[nodiscard]] std::wstring const& GetText() const {
		return m_Text;
	}

	struct Target {
		std::wstring Distro;
		uint32_t Pid{ 0 };
	};
	// the process Go to Process chose
	[[nodiscard]] std::optional<Target> const& GetTarget() const {
		return m_Target;
	}

	BEGIN_DLGRESIZE_MAP(CWslFindDlg)
		DLGRESIZE_CONTROL(IDC_WF_TEXT, DLSZ_SIZE_X)
		DLGRESIZE_CONTROL(IDC_WF_DISTRO, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_WF_FIND, DLSZ_MOVE_X)
		DLGRESIZE_CONTROL(IDC_WF_LIST, DLSZ_SIZE_X | DLSZ_SIZE_Y)
		DLGRESIZE_CONTROL(IDC_WF_STATUS, DLSZ_SIZE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_WF_GOTO, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDC_WF_COPY, DLSZ_MOVE_X | DLSZ_MOVE_Y)
		DLGRESIZE_CONTROL(IDCANCEL, DLSZ_MOVE_X | DLSZ_MOVE_Y)
	END_DLGRESIZE_MAP()

	BEGIN_MSG_MAP(CWslFindDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_FOUND, OnFound)
		COMMAND_ID_HANDLER(IDC_WF_FIND, OnFind)
		COMMAND_ID_HANDLER(IDC_WF_GOTO, OnGoTo)
		COMMAND_ID_HANDLER(IDC_WF_COPY, OnCopy)
		COMMAND_ID_HANDLER(IDCANCEL, OnClose)
		NOTIFY_HANDLER(IDC_WF_LIST, NM_DBLCLK, OnDoubleClick)
		NOTIFY_HANDLER(IDC_WF_LIST, LVN_ITEMCHANGED, OnItemChanged)
		NOTIFY_HANDLER(IDC_WF_LIST, LVN_KEYDOWN, OnListKeyDown)
		CHAIN_MSG_MAP(CDpiDialogResize<CWslFindDlg>)
		CHAIN_MSG_MAP(CDialogResize<CWslFindDlg>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	static constexpr UINT WM_FOUND = WM_APP + 1;	// wParam: the search's ID; lParam: a new Found, the receiver's to delete
	static constexpr size_t MaxResults = 10000;

	struct Found {
		std::wstring Distro;
		bool Ok{ false };
		std::vector<WinSys::WslFoundFile> Files;
		std::wstring Error;
	};
	struct Result {
		std::wstring Distro;
		WinSys::WslFoundFile File;
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnFound(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnFind(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnClose(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnListKeyDown(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);

	void UpdateButtons();
	[[nodiscard]] std::wstring RowText(Result const& r) const;

	std::vector<std::wstring> m_Distros;
	std::wstring m_Text;
	std::wstring m_Selected;
	std::vector<Result> m_Results;
	std::optional<Target> m_Target;
	int m_SearchId{ 0 };
	int m_Pending{ 0 };	// distributions the search hasn't answered for
	std::wstring m_Errors;
	CListViewCtrl m_List;
	CComboBox m_DistroCombo;
};
