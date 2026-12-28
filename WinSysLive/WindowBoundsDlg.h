#pragma once

#include "resource.h"

//
// The Windows page's Size and Position...: a window's left, top, width and height, as WinSys ProcessWindows::GetBounds has
// them (screen coordinates, or the parent's client area's for a child window). OK with something that isn't a number, or a
// negative size, says so in the dialog and keeps it open; the caller applies GetBounds (ProcessWindows::SetBounds).
//
class CWindowBoundsDlg : public CDialogImpl<CWindowBoundsDlg> {
public:
	enum { IDD = IDD_WINDOW_BOUNDS };

	CWindowBoundsDlg(std::wstring window, std::wstring hint, RECT const& bounds) :
		m_Window(std::move(window)), m_Hint(std::move(hint)), m_Bounds(bounds) {}

	RECT const& GetBounds() const {
		return m_Bounds;
	}

	BEGIN_MSG_MAP(CWindowBoundsDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		COMMAND_ID_HANDLER(IDOK, OnCloseCmd)
		COMMAND_ID_HANDLER(IDCANCEL, OnCloseCmd)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnCloseCmd(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	std::wstring m_Window, m_Hint;
	CRect m_Bounds;
};
