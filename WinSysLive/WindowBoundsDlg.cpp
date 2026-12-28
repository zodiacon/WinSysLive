#include "pch.h"
#include "WindowBoundsDlg.h"

LRESULT CWindowBoundsDlg::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	SetDlgItemText(IDC_WB_WINDOW, m_Window.c_str());
	SetDlgItemText(IDC_WB_STATUS, m_Hint.c_str());
	SetDlgItemInt(IDC_WB_LEFT, m_Bounds.left);
	SetDlgItemInt(IDC_WB_TOP, m_Bounds.top);
	SetDlgItemInt(IDC_WB_WIDTH, m_Bounds.Width());
	SetDlgItemInt(IDC_WB_HEIGHT, m_Bounds.Height());
	CEdit width(GetDlgItem(IDC_WB_WIDTH));
	width.SetSel(0, -1);
	width.SetFocus();
	CenterWindow(GetParent());
	return FALSE;	// the focus is set
}

LRESULT CWindowBoundsDlg::OnCloseCmd(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (wID == IDOK) {
		// a window's coordinates are 16 bits in its messages
		const int limit = 32767;
		int values[4];
		const UINT ids[] = { IDC_WB_LEFT, IDC_WB_TOP, IDC_WB_WIDTH, IDC_WB_HEIGHT };
		for (int i = 0; i < _countof(ids); i++) {
			bool size = i >= 2;
			BOOL valid;
			values[i] = (int)GetDlgItemInt(ids[i], &valid);
			if (!valid || values[i] > limit || values[i] < (size ? 0 : -limit)) {
				SetDlgItemText(IDC_WB_STATUS, std::format(L"Enter a whole number from {} to {}.", size ? 0 : -limit, limit).c_str());
				CEdit edit(GetDlgItem(ids[i]));
				edit.SetFocus();
				edit.SetSel(0, -1);
				::MessageBeep(MB_ICONWARNING);
				return 0;
			}
		}
		m_Bounds = CRect(CPoint(values[0], values[1]), CSize(values[2], values[3]));
	}
	EndDialog(wID);
	return 0;
}
