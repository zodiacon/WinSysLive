#include "pch.h"
#include "WslPortsDlg.h"
#include <WinSys/Connections.h>
#include <ListViewhelper.h>
#include <ClipboardHelper.h>

using namespace WinSys;

CWslPortsDlg::CWslPortsDlg(std::vector<std::wstring> distros, std::unordered_set<uint32_t> relays) :
	m_Distros(std::move(distros)), m_Relays(std::move(relays)) {
}

LRESULT CWslPortsDlg::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	auto dpi = ::GetDpiForWindow(m_hWnd);
	auto width = [&](int w) { return ::MulDiv(w, dpi, 96); };
	m_List.Attach(GetDlgItem(IDC_WP_LIST));
	m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_HEADERDRAGDROP);
	static const struct {
		PCWSTR Name;
		int Width, Format;
	} columns[] = {
		{ L"Distribution", 110, LVCFMT_LEFT }, { L"PID", 60, LVCFMT_RIGHT }, { L"Process", 120, LVCFMT_LEFT },
		{ L"Protocol", 65, LVCFMT_LEFT }, { L"State", 90, LVCFMT_LEFT }, { L"Local Address", 120, LVCFMT_LEFT },
		{ L"Local Port", 70, LVCFMT_RIGHT }, { L"Remote Address", 120, LVCFMT_LEFT }, { L"Remote Port", 80, LVCFMT_RIGHT },
		{ L"From Windows", 220, LVCFMT_LEFT },
	};
	static_assert(_countof(columns) == (int)Column::Count);
	for (int i = 0; i < _countof(columns); i++)
		m_List.InsertColumn(i, columns[i].Name, columns[i].Format, width(columns[i].Width));
	ListViewHelper::EnableColumnDpiScaling(m_List);
	m_Listening.Attach(GetDlgItem(IDC_WP_LISTENING));
	m_Listening.SetCheck(BST_CHECKED);

	DlgResize_Init(true, true);
	InitDpi();
	CenterWindow(GetParent());
	if (m_Distros.empty())
		SetDlgItemText(IDC_WP_STATUS, L"No distribution is running.");
	else
		Read();
	UpdateButtons();
	return TRUE;
}

LRESULT CWslPortsDlg::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// a read going on finishes on its own (wsl.exe has a time limit); its answer finds no window and is dropped
	m_ReadId++;
	return 0;
}

bool CWslPortsDlg::IsListener(WslSocket const& s) {
	// a TCP listener, or a UDP socket waiting for anyone's datagrams
	return s.Listening || (s.Kind == WslSocketKind::Udp && s.State == 7);
}

void CWslPortsDlg::Read() {
	if (m_Reading || m_Distros.empty())
		return;
	m_Reading = true;
	SetDlgItemText(IDC_WP_STATUS, L"Reading...");
	UpdateButtons();
	std::thread([hWnd = m_hWnd, id = ++m_ReadId, distros = m_Distros, relays = m_Relays] {
		auto result = ReadAll(distros, relays);
		if (::IsWindow(hWnd) && ::PostMessage(hWnd, WM_PORTS, id, reinterpret_cast<LPARAM>(result.get())))
			result.release();
		}).detach();
}

std::unique_ptr<CWslPortsDlg::ReadResult> CWslPortsDlg::ReadAll(std::vector<std::wstring> const& distros, std::unordered_set<uint32_t> const& relays) {
	auto result = std::make_unique<ReadResult>();
	// what identifies a socket across the distributions: its inode, or (closing ones have none) its ends and state
	auto key = [](WslSocket const& s) {
		return s.Inode ? std::to_wstring(s.Inode)
			: std::format(L"{} {}:{} {}:{} {}", (int)s.Kind, s.LocalAddress, s.LocalPort, s.RemoteAddress, s.RemotePort, s.State);
	};
	std::vector<std::pair<std::wstring, std::vector<WslPort>>> all;
	std::unordered_set<std::wstring> held;
	for (auto& distro : distros) {
		std::vector<WslPort> ports;
		std::wstring error;
		if (!WslDistros::GetPorts(distro, ports, error)) {
			result->Errors += (result->Errors.empty() ? L"" : L"; ") + distro + L": " + error.substr(0, error.find(L'\r'));
			continue;
		}
		for (auto& p : ports)
			if (p.Pid)
				held.insert(key(p.Socket));
		all.emplace_back(distro, std::move(ports));
	}
	// held by a process: under its distribution; held by none of them: once
	std::unordered_set<std::wstring> orphans;
	for (auto& [distro, ports] : all) {
		for (auto& p : ports) {
			if (p.Pid)
				result->Rows.push_back({ distro, std::move(p) });
			else if (auto k = key(p.Socket); !held.contains(k) && orphans.insert(k).second)
				result->Rows.push_back({ L"", std::move(p) });
		}
	}

	// what Windows forwards
	if (auto config = WslDistros::ReadWslConfig()) {
		for (auto& [name, value] : WslDistros::ParseConfig(*config))
			if (::_wcsicmp(name.c_str(), L"wsl2.networkingMode") == 0 && ::_wcsicmp(value.c_str(), L"mirrored") == 0)
				result->Mirrored = true;
	}
	std::unordered_set<uint32_t> relayed;
	if (auto connections = ConnectionInfo::Read()) {
		for (auto& c : *connections)
			if (c.IsTcp() && c.State == 2 /* MIB_TCP_STATE_LISTEN */ && relays.contains(c.Id.Pid))
				relayed.insert(c.Id.LocalPort);
	}
	result->Relaying = !relayed.empty();
	auto proxies = WslDistros::GetPortProxies();
	for (auto& row : result->Rows) {
		auto& s = row.Port.Socket;
		if (s.Kind != WslSocketKind::Tcp || !s.Listening)
			continue;
		std::wstring text;
		auto add = [&](std::wstring const& more) {
			text += (text.empty() ? L"" : L"; ") + more;
		};
		if (result->Mirrored)
			add(std::format(L"port {} (mirrored)", s.LocalPort));
		if (relayed.contains(s.LocalPort))
			add(std::format(L"localhost:{} (wslrelay)", s.LocalPort));
		for (auto& p : proxies)
			if (p.ConnectPort == s.LocalPort)
				add(std::format(L"{}:{} (portproxy to {})", p.ListenV6 ? L"[" + p.ListenAddress + L"]" : p.ListenAddress, p.ListenPort, p.ConnectAddress));
		row.FromWindows = std::move(text);
	}
	return result;
}

LRESULT CWslPortsDlg::OnPorts(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<ReadResult> result(reinterpret_cast<ReadResult*>(lParam));
	if ((int)wParam != m_ReadId)
		return 0;
	m_Reading = false;
	m_Rows = std::move(result->Rows);
	auto listening = std::ranges::count_if(m_Rows, [](auto& r) { return r.Port.Socket.Listening; });
	auto forwarded = std::ranges::count_if(m_Rows, [](auto& r) { return !r.FromWindows.empty(); });
	m_Summary = std::format(L"{} sockets, {} TCP listening, {} reached from Windows; networking: {}", m_Rows.size(), listening, forwarded,
		result->Mirrored ? L"mirrored" : result->Relaying ? L"NAT, localhost forwarded by wslrelay" : L"NAT");
	if (!result->Errors.empty())
		m_Summary += L" (" + result->Errors + L")";
	Fill();
	UpdateButtons();
	return 0;
}

std::wstring CWslPortsDlg::GetText(Row const& row, Column column) const {
	auto& s = row.Port.Socket;
	switch (column) {
		case Column::Distro: return row.Distro;
		case Column::Pid: return row.Port.Pid ? std::to_wstring(row.Port.Pid) : L"";
		case Column::Process: return row.Port.Pid ? row.Port.ProcessName : L"(none)";
		case Column::Protocol: return WslProtocol::SocketKindName(s);
		case Column::State: return WslProtocol::SocketStateName(s);
		case Column::LocalAddress: return s.LocalAddress;
		case Column::LocalPort: return std::to_wstring(s.LocalPort);
		case Column::RemoteAddress: return s.RemotePort ? s.RemoteAddress : L"";
		case Column::RemotePort: return s.RemotePort ? std::to_wstring(s.RemotePort) : L"";
		case Column::FromWindows: return row.FromWindows;
	}
	return L"";
}

void CWslPortsDlg::Fill() {
	const Row* selected = GetSelected();
	std::optional<std::pair<uint64_t, uint32_t>> keep;
	if (selected)
		keep = { selected->Port.Socket.Inode, selected->Port.Pid };
	bool listening = m_Listening.GetCheck() == BST_CHECKED;
	m_Shown.clear();
	for (size_t i = 0; i < m_Rows.size(); i++)
		if (!listening || IsListener(m_Rows[i].Port.Socket))
			m_Shown.push_back(i);
	auto column = m_SortColumn;
	auto ascending = m_SortAscending;
	auto number = [](auto a, auto b) { return a < b ? -1 : a > b ? 1 : 0; };
	std::ranges::stable_sort(m_Shown, [&](size_t a, size_t b) {
		auto& x = m_Rows[a];
		auto& y = m_Rows[b];
		int cmp;
		switch (column) {
			case Column::Pid: cmp = number(x.Port.Pid, y.Port.Pid); break;
			case Column::LocalPort: cmp = number(x.Port.Socket.LocalPort, y.Port.Socket.LocalPort); break;
			case Column::RemotePort: cmp = number(x.Port.Socket.RemotePort, y.Port.Socket.RemotePort); break;
			default: cmp = ::_wcsicmp(GetText(x, column).c_str(), GetText(y, column).c_str()); break;
		}
		if (cmp == 0)
			cmp = number(x.Port.Socket.LocalPort, y.Port.Socket.LocalPort);
		if (cmp == 0)
			cmp = ::_wcsicmp(GetText(x, Column::Protocol).c_str(), GetText(y, Column::Protocol).c_str());
		return ascending ? cmp < 0 : cmp > 0;
		});
	m_List.SetItemCountEx((int)m_Shown.size(), LVSICF_NOSCROLL);
	m_List.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	if (keep) {
		for (size_t i = 0; i < m_Shown.size(); i++) {
			auto& p = m_Rows[m_Shown[i]].Port;
			if (p.Socket.Inode == keep->first && p.Pid == keep->second) {
				m_List.SetItemState((int)i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
				m_List.EnsureVisible((int)i, FALSE);
				break;
			}
		}
	}
	m_List.RedrawItems(0, (std::max)(0, (int)m_Shown.size() - 1));
	SetDlgItemText(IDC_WP_STATUS, m_Summary.c_str());
}

CWslPortsDlg::Row const* CWslPortsDlg::GetSelected() const {
	int sel = m_List.GetSelectedIndex();
	return sel >= 0 && sel < (int)m_Shown.size() ? &m_Rows[m_Shown[sel]] : nullptr;
}

void CWslPortsDlg::UpdateButtons() {
	auto row = GetSelected();
	GetDlgItem(IDC_WP_GOTO).EnableWindow(row && row->Port.Pid);
	GetDlgItem(IDC_WP_COPY).EnableWindow(!m_Shown.empty());
	GetDlgItem(IDC_WP_REFRESH).EnableWindow(!m_Reading && !m_Distros.empty());
}

LRESULT CWslPortsDlg::OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto& item = reinterpret_cast<NMLVDISPINFO*>(hdr)->item;
	if ((item.mask & LVIF_TEXT) && item.iItem < (int)m_Shown.size())
		wcsncpy_s(item.pszText, item.cchTextMax, GetText(m_Rows[m_Shown[item.iItem]], (Column)item.iSubItem).c_str(), _TRUNCATE);
	return 0;
}

LRESULT CWslPortsDlg::OnColumnClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto column = (Column)reinterpret_cast<NMLISTVIEW*>(hdr)->iSubItem;
	if (column == m_SortColumn)
		m_SortAscending = !m_SortAscending;
	else {
		m_SortColumn = column;
		m_SortAscending = true;
	}
	Fill();
	return 0;
}

LRESULT CWslPortsDlg::OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	UpdateButtons();
	return 0;
}

LRESULT CWslPortsDlg::OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto row = GetSelected();
	if (!row || !row->Port.Pid)
		return 0;
	m_Target = Target{ row->Distro, row->Port.Pid };
	EndDialog(IDOK);
	return 0;
}

LRESULT CWslPortsDlg::OnDoubleClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	if (reinterpret_cast<NMITEMACTIVATE*>(hdr)->iItem >= 0) {
		BOOL handled;
		OnGoTo(0, IDC_WP_GOTO, nullptr, handled);
	}
	return 0;
}

std::wstring CWslPortsDlg::RowText(Row const& row) const {
	std::wstring text;
	for (int c = 0; c < (int)Column::Count; c++)
		text += (c ? L"\t" : L"") + GetText(row, (Column)c);
	return text;
}

LRESULT CWslPortsDlg::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	std::wstring text;
	if (auto row = GetSelected())
		text = RowText(*row);
	else
		for (auto i : m_Shown)
			text += RowText(m_Rows[i]) + L"\r\n";
	ClipboardHelper::CopyText(m_hWnd, text.c_str());
	return 0;
}

LRESULT CWslPortsDlg::OnListKeyDown(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto kd = reinterpret_cast<NMLVKEYDOWN*>(hdr);
	BOOL handled;
	if (kd->wVKey == 'C' && ::GetKeyState(VK_CONTROL) < 0)
		OnCopy(0, IDC_WP_COPY, nullptr, handled);
	else if (kd->wVKey == VK_F5)
		Read();
	return 0;
}

LRESULT CWslPortsDlg::OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Read();
	return 0;
}

LRESULT CWslPortsDlg::OnListening(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Fill();
	UpdateButtons();
	return 0;
}

LRESULT CWslPortsDlg::OnClose(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	EndDialog(wID);
	return 0;
}
