#include "pch.h"
#include "WslFindDlg.h"
#include <ListViewhelper.h>
#include <ClipboardHelper.h>

using namespace WinSys;

CWslFindDlg::CWslFindDlg(std::vector<std::wstring> distros, std::wstring text, std::wstring selected) :
	m_Distros(std::move(distros)), m_Text(std::move(text)), m_Selected(std::move(selected)) {
}

LRESULT CWslFindDlg::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	auto dpi = ::GetDpiForWindow(m_hWnd);
	auto width = [&](int w) { return ::MulDiv(w, dpi, 96); };
	m_List.Attach(GetDlgItem(IDC_WF_LIST));
	m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP);
	m_List.InsertColumn(0, L"Distribution", LVCFMT_LEFT, width(110));
	m_List.InsertColumn(1, L"PID", LVCFMT_RIGHT, width(60));
	m_List.InsertColumn(2, L"Process", LVCFMT_LEFT, width(120));
	m_List.InsertColumn(3, L"Type", LVCFMT_LEFT, width(110));
	m_List.InsertColumn(4, L"Path", LVCFMT_LEFT, width(420));
	ListViewHelper::EnableColumnDpiScaling(m_List);

	m_DistroCombo.Attach(GetDlgItem(IDC_WF_DISTRO));
	m_DistroCombo.AddString(L"All running");
	for (auto& d : m_Distros)
		m_DistroCombo.AddString(d.c_str());
	int sel = 0;
	for (size_t i = 0; i < m_Distros.size(); i++)
		if (m_Distros[i] == m_Selected)
			sel = (int)i + 1;
	m_DistroCombo.SetCurSel(sel);

	SetDlgItemText(IDC_WF_TEXT, m_Text.c_str());
	SetDlgItemText(IDC_WF_STATUS, m_Distros.empty() ? L"No distribution is running." : L"Type part of a path: a file, a library, a device, socket:[...]");
	DlgResize_Init(true, true);
	InitDpi();
	CenterWindow(GetParent());
	UpdateButtons();
	CEdit edit(GetDlgItem(IDC_WF_TEXT));
	edit.SetFocus();
	edit.SetSel(0, -1);
	return FALSE;	// the focus is set
}

LRESULT CWslFindDlg::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// a search going on finishes on its own (wsl.exe has a time limit); its answers find no window and are dropped
	m_SearchId++;
	return 0;
}

LRESULT CWslFindDlg::OnFind(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (m_Distros.empty())
		return 0;
	CString text;
	GetDlgItemText(IDC_WF_TEXT, text);
	text.Trim();
	if (text.IsEmpty()) {
		::MessageBeep(MB_ICONWARNING);
		GetDlgItem(IDC_WF_TEXT).SetFocus();
		return 0;
	}
	m_Text = (PCWSTR)text;
	std::vector<std::wstring> distros;
	if (int sel = m_DistroCombo.GetCurSel(); sel > 0 && sel <= (int)m_Distros.size())
		distros.push_back(m_Distros[sel - 1]);
	else
		distros = m_Distros;

	m_List.DeleteAllItems();
	m_Results.clear();
	m_Errors.clear();
	m_Pending = (int)distros.size();
	int id = ++m_SearchId;
	SetDlgItemText(IDC_WF_STATUS, L"Searching...");
	GetDlgItem(IDC_WF_FIND).EnableWindow(FALSE);
	UpdateButtons();
	// one after the other: each is a wsl.exe of its own, as root in the distribution
	std::thread([hWnd = m_hWnd, id, distros = std::move(distros), text = m_Text] {
		for (auto& distro : distros) {
			auto found = std::make_unique<Found>();
			found->Distro = distro;
			found->Ok = WslDistros::FindFiles(distro, text, found->Files, found->Error);
			if (!::IsWindow(hWnd) || !::PostMessage(hWnd, WM_FOUND, id, reinterpret_cast<LPARAM>(found.get())))
				return;
			found.release();
		}
		}).detach();
	return 0;
}

LRESULT CWslFindDlg::OnFound(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<Found> found(reinterpret_cast<Found*>(lParam));
	if ((int)wParam != m_SearchId)
		return 0;
	m_Pending--;
	if (!found->Ok)
		m_Errors += (m_Errors.empty() ? L"" : L"; ") + found->Distro + L": " + found->Error.substr(0, found->Error.find(L'\r'));
	// /proc's order is the PIDs' text order
	std::ranges::stable_sort(found->Files, {}, &WslFoundFile::Pid);
	m_List.SetRedraw(FALSE);
	for (auto& f : found->Files) {
		if (m_Results.size() >= MaxResults)
			break;
		int n = m_List.GetItemCount();
		m_Results.push_back({ found->Distro, std::move(f) });
		auto& r = m_Results.back();
		m_List.InsertItem(n, r.Distro.c_str());
		m_List.SetItemText(n, 1, std::to_wstring(r.File.Pid).c_str());
		m_List.SetItemText(n, 2, r.File.ProcessName.c_str());
		m_List.SetItemText(n, 3, r.File.Mapped ? L"Mapped file" : std::format(L"Descriptor {}", r.File.Fd).c_str());
		m_List.SetItemText(n, 4, r.File.Path.c_str());
		m_List.SetItemData(n, (DWORD_PTR)(m_Results.size() - 1));
	}
	m_List.SetRedraw(TRUE);
	auto status = m_Pending > 0 ? std::format(L"Searching... {} found so far", m_Results.size())
		: m_Results.size() >= MaxResults ? std::format(L"The first {} found", MaxResults)
		: std::format(L"{} found", m_Results.size());
	if (!m_Errors.empty())
		status += L" (" + m_Errors + L")";
	SetDlgItemText(IDC_WF_STATUS, status.c_str());
	if (m_Pending == 0)
		GetDlgItem(IDC_WF_FIND).EnableWindow(TRUE);
	return 0;
}

void CWslFindDlg::UpdateButtons() {
	bool selected = m_List.GetSelectedIndex() >= 0;
	GetDlgItem(IDC_WF_GOTO).EnableWindow(selected);
	GetDlgItem(IDC_WF_COPY).EnableWindow(m_List.GetItemCount() > 0);
	GetDlgItem(IDC_WF_FIND).EnableWindow(!m_Distros.empty() && m_Pending == 0);
}

LRESULT CWslFindDlg::OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	UpdateButtons();
	return 0;
}

LRESULT CWslFindDlg::OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	int sel = m_List.GetSelectedIndex();
	if (sel < 0)
		return 0;
	auto& r = m_Results[m_List.GetItemData(sel)];
	m_Target = Target{ r.Distro, r.File.Pid };
	EndDialog(IDOK);
	return 0;
}

LRESULT CWslFindDlg::OnDoubleClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	if (reinterpret_cast<NMITEMACTIVATE*>(hdr)->iItem >= 0) {
		BOOL handled;
		OnGoTo(0, IDC_WF_GOTO, nullptr, handled);
	}
	return 0;
}

std::wstring CWslFindDlg::RowText(Result const& r) const {
	return std::format(L"{}\t{}\t{}\t{}\t{}", r.Distro, r.File.Pid, r.File.ProcessName,
		r.File.Mapped ? std::wstring(L"Mapped file") : std::format(L"Descriptor {}", r.File.Fd), r.File.Path);
}

LRESULT CWslFindDlg::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the selected result, or all of them
	std::wstring text;
	if (int sel = m_List.GetSelectedIndex(); sel >= 0)
		text = RowText(m_Results[m_List.GetItemData(sel)]);
	else
		for (int i = 0; i < m_List.GetItemCount(); i++)
			text += RowText(m_Results[m_List.GetItemData(i)]) + L"\r\n";
	ClipboardHelper::CopyText(m_hWnd, text.c_str());
	return 0;
}

LRESULT CWslFindDlg::OnListKeyDown(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto kd = reinterpret_cast<NMLVKEYDOWN*>(hdr);
	if (kd->wVKey == 'C' && ::GetKeyState(VK_CONTROL) < 0) {
		BOOL handled;
		OnCopy(0, IDC_WF_COPY, nullptr, handled);
	}
	return 0;
}

LRESULT CWslFindDlg::OnClose(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	EndDialog(wID);
	return 0;
}
