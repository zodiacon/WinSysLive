#include "pch.h"
#include "WslStatusPage.h"
#include <ClipboardHelper.h>

using namespace WinSys;

CWslStatusPage::CWslStatusPage() {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"Status";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_CAPABILITY);
}

void CWslStatusPage::Update(WslDetails const& details, std::unordered_map<uint32_t, std::wstring> const* users) {
	m_Access = details.StatusAccess;
	if (details.StatusAccess == WslAccess::Ok) {
		m_Rows = MakeRows(details, users);
		m_Read = true;
	}
	if (!m_List)
		return;
	m_List.SetRows(m_Rows);
	ShowStatus();
}

void CWslStatusPage::SetExited() {
	m_Exited = true;
	if (m_List)
		ShowStatus();
}

void CWslStatusPage::ShowStatus() {
	m_Status.SetWindowText(m_Exited ? L"The process has exited: its last values" : m_Access == WslAccess::Denied ? L"Not allowed to read the process's status."
		: m_Read ? L"" : L"Reading the process's status...");
}

LRESULT CWslStatusPage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	auto font = GetFont();
	m_List.Create(m_hWnd, IdList, 190);
	m_Status.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, IdStatus);
	m_Status.SetFont(font);
	m_Copy.Create(m_hWnd, rcDefault, L"&Copy All", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdCopy);
	m_Copy.SetFont(font);
	m_List.SetRows(m_Rows);
	ShowStatus();
	// the page's WM_SIZE came before its controls were made
	CRect rc;
	GetClientRect(&rc);
	BOOL handled;
	OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
	return TRUE;
}

LRESULT CWslStatusPage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	if (!m_List)
		return 0;
	int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
	// the General page's margins and buttons, in dialog units
	CRect units(7, 52, 14, 6);
	MapDialogRect(&units);
	int margin = units.left, bw = units.top, bh = units.right, gap = units.bottom;
	int y = cy - margin - bh;
	m_List.MoveWindow(margin, margin, (std::max)(0, cx - 2 * margin), (std::max)(0, y - gap - margin));
	m_List.FitValueColumn();
	int x = cx - margin - bw;
	m_Copy.MoveWindow(x, y, bw, bh);
	m_Status.MoveWindow(margin, y, (std::max)(0, x - gap - margin), bh);
	return 0;
}

LRESULT CWslStatusPage::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	ClipboardHelper::CopyText(m_hWnd, m_List.Text().c_str());
	return 0;
}
