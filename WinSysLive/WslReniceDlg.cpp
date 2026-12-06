#include "pch.h"
#include "WslReniceDlg.h"
#include <WinSys/Wsl.h>

using namespace WinSys;

namespace {
	PCWSTR const Hint = L"From -20 (the highest priority) to 19 (the lowest).";
}

LRESULT CWslReniceDlg::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	SetDlgItemText(IDC_RN_PROMPT, m_Prompt.c_str());
	SetDlgItemText(IDC_RN_STATUS, Hint);
	CUpDownCtrl spin(GetDlgItem(IDC_RN_SPIN));
	spin.SetRange32(WslDistros::MinNice, WslDistros::MaxNice);
	spin.SetPos32(m_Nice);
	CEdit edit(GetDlgItem(IDC_RN_NICE));
	edit.SetSel(0, -1);
	edit.SetFocus();
	CenterWindow(GetParent());
	return FALSE;	// the focus is set
}

LRESULT CWslReniceDlg::OnChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (IsWindowVisible())
		SetDlgItemText(IDC_RN_STATUS, Hint);
	return 0;
}

LRESULT CWslReniceDlg::OnCloseCmd(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (wID == IDOK) {
		CString text;
		GetDlgItemText(IDC_RN_NICE, text);
		text.Trim();
		wchar_t* end = nullptr;
		auto nice = wcstol(text, &end, 10);
		if (text.IsEmpty() || *end || nice < WslDistros::MinNice || nice > WslDistros::MaxNice) {
			SetDlgItemText(IDC_RN_STATUS, (std::wstring(L"Not a nice value. ") + Hint).c_str());
			CEdit edit(GetDlgItem(IDC_RN_NICE));
			edit.SetFocus();
			edit.SetSel(0, -1);
			::MessageBeep(MB_ICONWARNING);
			return 0;
		}
		m_Nice = (int)nice;
	}
	EndDialog(wID);
	return 0;
}
