#pragma once

#include "resource.h"

//
// The WSL tab's Renice...: a Linux process's new nice value, -20 (the highest priority) to 19 (the lowest), in an edit
// box with arrows. OK with text that isn't one says so in the dialog and keeps it open; the caller applies GetNice
// (WinSys WslDistros::Renice, as root).
//
class CWslReniceDlg : public CDialogImpl<CWslReniceDlg> {
public:
	enum { IDD = IDD_WSL_RENICE };

	CWslReniceDlg(std::wstring prompt, int nice) : m_Prompt(std::move(prompt)), m_Nice(nice) {}

	int GetNice() const {
		return m_Nice;
	}

	BEGIN_MSG_MAP(CWslReniceDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		COMMAND_HANDLER(IDC_RN_NICE, EN_CHANGE, OnChanged)
		COMMAND_ID_HANDLER(IDOK, OnCloseCmd)
		COMMAND_ID_HANDLER(IDCANCEL, OnCloseCmd)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCloseCmd(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	std::wstring m_Prompt;
	int m_Nice;
};
