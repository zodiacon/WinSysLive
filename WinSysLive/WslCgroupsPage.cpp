#include "pch.h"
#include "WslCgroupsPage.h"
#include "WslDistroSheet.h"
#include "FormatHelper.h"
#include "ViewBase.h"
#include <WTLHelper.h>
#include <ClipboardHelper.h>
#include <ListViewhelper.h>

using namespace WinSys;

CWslCgroupsPage::CWslCgroupsPage(WslDistroProperties const& props) : m_Props(props) {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"Control Groups";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_CGROUP);
}

LRESULT CWslCgroupsPage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	static const struct {
		PCWSTR Name;
		int Width, Format;
	} columns[] = {
		{ L"Group / Process", 300, LVCFMT_LEFT }, { L"PID", 60, LVCFMT_RIGHT }, { L"Processes", 70, LVCFMT_RIGHT }, { L"Tasks", 50, LVCFMT_RIGHT },
		{ L"Memory", 75, LVCFMT_RIGHT }, { L"Memory Limit", 90, LVCFMT_RIGHT }, { L"Peak Memory", 90, LVCFMT_RIGHT }, { L"Swap", 70, LVCFMT_RIGHT },
		{ L"CPU Time", 95, LVCFMT_RIGHT }, { L"CPU Weight", 80, LVCFMT_RIGHT }, { L"CPU Limit", 100, LVCFMT_RIGHT }, { L"Task Limit", 70, LVCFMT_RIGHT },
		{ L"State", 80, LVCFMT_LEFT }, { L"Controllers", 220, LVCFMT_LEFT },
	};
	static_assert(_countof(columns) == (int)Column::_Count);
	auto font = GetFont();
	auto dpi = ::GetDpiForWindow(m_hWnd);
	m_Tree.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_TABSTOP, 0, IdTree);
	m_Tree.SetCallbackMode(true);
	m_Tree.SetExtendedStyle(m_Tree.GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	SuspendHookWhilePainting(m_Tree.GetListCtrl());
	// the groups' and the processes' icons, in the order Fill uses
	int size = ::GetSystemMetricsForDpi(SM_CXSMICON, dpi);
	m_Images.Create(size, size, ILC_COLOR32 | ILC_MASK, 2, 1);
	for (UINT id : { IDI_CGROUP, IDI_PROCESS }) {
		CIcon icon;
		::LoadIconWithScaleDown(_Module.GetResourceInstance(), MAKEINTRESOURCE(id), size, size, &icon.m_hIcon);
		m_Images.AddIcon(icon);
	}
	m_Tree.GetListCtrl().ModifyStyle(0, LVS_SHAREIMAGELISTS);
	m_Tree.SetImageList(m_Images, LVSIL_SMALL);
	for (int i = 0; i < _countof(columns); i++) {
		m_Tree.InsertColumn(i, columns[i].Name, ::MulDiv(columns[i].Width, dpi, 96), columns[i].Format);
		m_Tree.SetColumnSortable(i, true);
	}
	m_Tree.SetSortColumn(m_SortColumn, 1);
	// the TreeListView doesn't scale its column widths to a new DPI
	ListViewHelper::EnableColumnDpiScaling(m_Tree.GetListCtrl());

	m_ShowProcesses.Create(m_hWnd, rcDefault, L"&Show Processes", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, IdShowProcesses);
	m_ShowProcesses.SetCheck(BST_CHECKED);
	m_Status.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, IdStatus);
	m_GoTo.Create(m_hWnd, rcDefault, L"&Go to Process", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdGoTo);
	m_Refresh.Create(m_hWnd, rcDefault, L"&Refresh", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdRefresh);
	for (HWND h : { m_ShowProcesses.m_hWnd, m_Status.m_hWnd, m_GoTo.m_hWnd, m_Refresh.m_hWnd })
		CWindow(h).SetFont(font);
	if (!m_Props.Running)
		m_Status.SetWindowText(L"Not running: start it to see its control groups.");
	UpdateButtons();
	// the page's WM_SIZE came before its controls were made
	CRect rc;
	GetClientRect(&rc);
	BOOL handled;
	OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
	return TRUE;
}

int CWslCgroupsPage::OnSetActive() {
	// read when first shown: the General page alone needn't ask
	if (!m_Read) {
		m_Read = true;
		Read();
	}
	return 0;
}

LRESULT CWslCgroupsPage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	if (!m_Tree.IsWindow())
		return 0;
	int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
	// the other pages' margins and buttons, in dialog units
	CRect units(7, 60, 14, 4), check(0, 0, 70, 0);
	MapDialogRect(&units);
	MapDialogRect(&check);
	int margin = units.left, bw = units.top, bh = units.right, gap = units.bottom;
	int y = cy - margin - bh;
	// all at once and without their old pixels, which would be left on the controls next to them
	auto hdwp = ::BeginDeferWindowPos(5);
	auto move = [&](HWND hWnd, int left, int top, int width, int height) {
		if (hdwp)
			hdwp = ::DeferWindowPos(hdwp, hWnd, nullptr, left, top, (std::max)(0, width), (std::max)(0, height),
				SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
	};
	move(m_Tree, margin, margin, cx - 2 * margin, y - 2 * gap - margin);
	int x = cx - margin - bw;
	for (HWND h : { m_Refresh.m_hWnd, m_GoTo.m_hWnd }) {
		move(h, x, y, bw, bh);
		x -= bw + gap;
	}
	move(m_ShowProcesses, margin, y, check.Width(), bh);
	int sx = margin + check.Width() + gap;
	move(m_Status, sx, y, x + bw - gap - sx, bh);
	if (hdwp)
		::EndDeferWindowPos(hdwp);
	return 0;
}

LRESULT CWslCgroupsPage::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	// a read in progress finishes (wsl.exe has a time limit); its answer finds no window and is dropped
	if (m_Reader.joinable())
		m_Reader.detach();
	bHandled = FALSE;
	return 0;
}

void CWslCgroupsPage::Read() {
	if (m_Reading || !m_Props.Running)
		return;
	m_Reading = true;
	m_Status.SetWindowText(L"Reading the control groups...");
	UpdateButtons();
	if (m_Reader.joinable())
		m_Reader.join();
	m_Reader = std::jthread([hWnd = m_hWnd, name = m_Props.Distro.Name] {
		auto result = std::make_unique<CgroupsResult>();
		result->Ok = WslDistros::GetCgroups(name, result->Groups, result->Error);
		if (::PostMessage(hWnd, WM_CGROUPS, 0, reinterpret_cast<LPARAM>(result.get())))
			result.release();
		});
}

LRESULT CWslCgroupsPage::OnCgroups(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<CgroupsResult> result(reinterpret_cast<CgroupsResult*>(lParam));
	m_Reading = false;
	if (result->Ok) {
		Fill(std::move(result->Groups));
		auto empty = std::ranges::count_if(m_Groups, [](auto& g) { return g.TotalProcesses == 0; });
		m_Status.SetWindowText(std::format(L"{} groups ({} empty), {} processes", m_Groups.size(), empty,
			m_Groups.empty() ? 0 : m_Groups[0].TotalProcesses).c_str());
	}
	else {
		Fill({});
		m_Status.SetWindowText((L"Can't read the control groups: " + result->Error.substr(0, result->Error.find(L'\r'))).c_str());
	}
	UpdateButtons();
	return 0;
}

CWslCgroupsPage::Row const* CWslCgroupsPage::GetRow(HTLITEM item) const {
	if (!item)
		return nullptr;
	auto index = (size_t)m_Tree.GetItemData(item);
	return index < m_Rows.size() ? &m_Rows[index] : nullptr;
}

WslCgroupProcess const* CWslCgroupsPage::GetSelectedProcess() const {
	auto row = GetRow(m_Tree.GetSelectedItem());
	return row && row->Process >= 0 ? &m_Groups[row->Group].Processes[row->Process] : nullptr;
}

void CWslCgroupsPage::Fill(std::vector<WslCgroupNode> groups) {
	// the selection and the collapsed groups, by path
	std::wstring selectedPath;
	uint32_t selectedPid = 0;
	if (auto row = GetRow(m_Tree.GetSelectedItem())) {
		selectedPath = m_Groups[row->Group].Path;
		if (row->Process >= 0)
			selectedPid = m_Groups[row->Group].Processes[row->Process].Pid;
	}
	std::unordered_set<std::wstring> collapsed;
	auto collect = [&](auto&& self, HTLITEM parent) -> void {
		for (auto item = m_Tree.GetChildItem(parent); item; item = m_Tree.GetNextSiblingItem(item))
			if (m_Tree.GetChildItem(item)) {
				if (!m_Tree.IsExpanded(item))
					collapsed.insert(m_Groups[GetRow(item)->Group].Path);
				self(self, item);
			}
	};
	collect(collect, TLV_ROOT);

	bool processes = m_ShowProcesses.GetCheck() == BST_CHECKED;
	m_Tree.BeginUpdate();
	m_Tree.DeleteAllItems();
	m_Groups = std::move(groups);
	m_Rows.clear();
	std::vector<HTLITEM> items(m_Groups.size());
	HTLITEM selected = nullptr;
	for (size_t i = 0; i < m_Groups.size(); i++) {
		auto& g = m_Groups[i];
		// a parent comes before its children
		items[i] = m_Tree.InsertItem(g.Parent < 0 ? TLV_ROOT : items[g.Parent], TLV_LAST, LPSTR_TEXTCALLBACK, 0, (LPARAM)m_Rows.size());
		m_Rows.push_back({ i });
		// also when its process is hidden or gone
		if (g.Path == selectedPath)
			selected = items[i];
		for (int p = 0; processes && p < (int)g.Processes.size(); p++) {
			auto item = m_Tree.InsertItem(items[i], TLV_LAST, LPSTR_TEXTCALLBACK, 1, (LPARAM)m_Rows.size());
			m_Rows.push_back({ i, p });
			if (g.Path == selectedPath && g.Processes[p].Pid == selectedPid)
				selected = item;
		}
	}
	Sort();
	for (size_t i = 0; i < m_Groups.size(); i++)
		if (collapsed.contains(m_Groups[i].Path))
			m_Tree.Expand(items[i], false);
	m_Tree.EndUpdate();
	if (selected)
		m_Tree.SelectItem(selected, false);
}

void CWslCgroupsPage::Sort() {
	m_Tree.SortChildren(TLV_ROOT, CompareItems, reinterpret_cast<LPARAM>(this), true);
}

int CALLBACK CWslCgroupsPage::CompareItems(HTLITEM h1, HTLITEM h2, LPARAM lParam) {
	auto page = reinterpret_cast<CWslCgroupsPage*>(lParam);
	auto& r1 = *page->GetRow(h1);
	auto& r2 = *page->GetRow(h2);
	// a group's own processes before its groups, whichever the direction
	bool p1 = r1.Process >= 0, p2 = r2.Process >= 0;
	if (p1 != p2)
		return p1 ? -1 : 1;
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : b < a ? 1 : 0; };
	auto column = (Column)page->m_SortColumn;
	int result = 0;
	if (p1) {
		auto& x = page->m_Groups[r1.Group].Processes[r1.Process];
		auto& y = page->m_Groups[r2.Group].Processes[r2.Process];
		if (column == Column::Name)
			result = ::_wcsicmp(x.Name.c_str(), y.Name.c_str());
		if (result == 0)
			result = compare(x.Pid, y.Pid);
	}
	else {
		auto& x = page->m_Groups[r1.Group];
		auto& y = page->m_Groups[r2.Group];
		switch (column) {
			case Column::Processes: result = compare(x.TotalProcesses, y.TotalProcesses); break;
			case Column::Tasks: result = compare(x.Tasks, y.Tasks); break;
			case Column::Memory: result = compare(x.Memory, y.Memory); break;
			case Column::MemoryLimit: result = compare(x.MemoryLimit.value_or(UINT64_MAX), y.MemoryLimit.value_or(UINT64_MAX)); break;
			case Column::PeakMemory: result = compare(x.PeakMemory, y.PeakMemory); break;
			case Column::Swap: result = compare(x.Swap, y.Swap); break;
			case Column::CpuTime: result = compare(x.CpuMicroseconds, y.CpuMicroseconds); break;
			case Column::CpuWeight: result = compare(x.CpuWeight, y.CpuWeight); break;
			case Column::CpuLimit: result = compare(x.CpuLimit.value_or(1e9), y.CpuLimit.value_or(1e9)); break;
			case Column::TaskLimit: result = compare(x.TaskLimit.value_or(UINT64_MAX), y.TaskLimit.value_or(UINT64_MAX)); break;
			case Column::State: case Column::Controllers:
				result = ::_wcsicmp(page->GetText(r1, column).c_str(), page->GetText(r2, column).c_str());
				break;
		}
		if (result == 0)
			result = ::_wcsicmp(x.Path.c_str(), y.Path.c_str());
	}
	return page->m_SortAscending ? result : -result;
}

std::wstring CWslCgroupsPage::GetText(Row const& row, Column column) const {
	auto& g = m_Groups[row.Group];
	if (row.Process >= 0) {
		auto& p = g.Processes[row.Process];
		return column == Column::Name ? p.Name : column == Column::Pid ? std::to_wstring(p.Pid) : L"";
	}
	auto number = [](uint64_t n) { return n ? std::to_wstring(n) : std::wstring(); };
	switch (column) {
		case Column::Name: return g.Parent < 0 ? g.Path : g.Path.substr(g.Path.rfind(L'/') + 1);
		case Column::Processes: return number(g.TotalProcesses);
		case Column::Tasks: return number(g.Tasks);
		case Column::Memory: return FormatHelper::FormatBytes(g.Memory);
		case Column::MemoryLimit: return !g.MemoryLimit ? L"" : *g.MemoryLimit ? FormatHelper::FormatBytes(*g.MemoryLimit) : L"0";
		case Column::PeakMemory: return FormatHelper::FormatBytes(g.PeakMemory);
		case Column::Swap: return FormatHelper::FormatBytes(g.Swap);
		case Column::CpuTime: return g.CpuMicroseconds ? FormatHelper::FormatTimeSpan(int64_t(g.CpuMicroseconds * 10)) : L"";
		case Column::CpuWeight: return number(g.CpuWeight);
		case Column::CpuLimit: return g.CpuLimit ? std::format(L"{:.4g} {}", *g.CpuLimit, *g.CpuLimit == 1 ? L"processor" : L"processors") : L"";
		case Column::TaskLimit: return g.TaskLimit ? std::to_wstring(*g.TaskLimit) : L"";
		case Column::State:
		{
			std::wstring text = g.Frozen ? L"Frozen" : g.TotalProcesses == 0 ? L"Empty" : L"";
			if (!g.Type.empty() && g.Type != L"domain")
				text += (text.empty() ? L"" : L", ") + g.Type;
			return text;
		}
		case Column::Controllers: return g.Controllers;
	}
	return L"";
}

LRESULT CWslCgroupsPage::OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto di = reinterpret_cast<NMTLVDISPINFO*>(hdr);
	if (auto row = GetRow(di->hItem); row && di->iSubItem < (int)Column::_Count)
		wcsncpy_s(di->pszText, di->cchTextMax, GetText(*row, (Column)di->iSubItem).c_str(), _TRUNCATE);
	return 0;
}

LRESULT CWslCgroupsPage::OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	// the buttons' too
	if (hdr->hwndFrom != m_Tree) {
		bHandled = FALSE;
		return 0;
	}
	auto cd = reinterpret_cast<NMTLVCUSTOMDRAW*>(hdr);
	if (cd->nmcd.dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW;
	if ((cd->nmcd.dwDrawStage & CDDS_ITEMPREPAINT) == CDDS_ITEMPREPAINT && cd->hItem)
		if (auto row = GetRow(cd->hItem); row && row->Process < 0 && m_Groups[row->Group].TotalProcesses == 0) {
			cd->clrText = RGB(128, 128, 128);
			return CDRF_NEWFONT;
		}
	return CDRF_DODEFAULT;
}

LRESULT CWslCgroupsPage::OnSort(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto ns = reinterpret_cast<NMTLVSORT*>(hdr);
	m_SortColumn = ns->iSubItem;
	m_SortAscending = ns->iDirection > 0;
	auto selected = m_Tree.GetSelectedItem();
	Sort();
	// follow the selection to its new place
	if (selected)
		m_Tree.SelectItem(selected);
	return 0;
}

LRESULT CWslCgroupsPage::OnSelChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	UpdateButtons();
	return 0;
}

LRESULT CWslCgroupsPage::OnActivate(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	GoToProcess();
	return 0;
}

void CWslCgroupsPage::UpdateButtons() {
	m_GoTo.EnableWindow(GetSelectedProcess() && ::IsWindow(m_Props.View));
	m_Refresh.EnableWindow(m_Props.Running && !m_Reading);
	m_ShowProcesses.EnableWindow(m_Props.Running);
}

void CWslCgroupsPage::GoToProcess() {
	auto process = GetSelectedProcess();
	if (!process || !::IsWindow(m_Props.View))
		return;
	auto distro = std::make_unique<std::wstring>(m_Props.Distro.Name);
	if (::PostMessage(m_Props.View, WM_WSL_GOTO_PROCESS, process->Pid, reinterpret_cast<LPARAM>(distro.get())))
		distro.release();
}

LRESULT CWslCgroupsPage::OnRightClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	if (hdr->hwndFrom != m_Tree) {
		bHandled = FALSE;
		return 0;
	}
	auto ia = reinterpret_cast<NMITEMACTIVATE*>(hdr);
	if (ia->iItem < 0)
		return 0;
	CPoint pt(ia->ptAction);
	m_Tree.GetListCtrl().ClientToScreen(&pt);
	ShowMenu(pt);
	return 0;
}

LRESULT CWslCgroupsPage::OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	// from the keyboard (-1, -1); a mouse click has its menu from NM_RCLICK
	auto item = m_Tree.GetSelectedItem();
	if (GET_X_LPARAM(lParam) != -1 || GET_Y_LPARAM(lParam) != -1 || !item || !m_Tree.IsChild(::GetFocus())) {
		bHandled = FALSE;
		return 0;
	}
	CRect rc;
	m_Tree.GetItemRect(item, &rc);
	CPoint pt(rc.left + 40, rc.bottom);
	m_Tree.GetListCtrl().ClientToScreen(&pt);
	ShowMenu(pt);
	return 0;
}

void CWslCgroupsPage::ShowMenu(POINT pt) {
	auto row = GetRow(m_Tree.GetSelectedItem());
	if (!row)
		return;
	enum { GoTo = 1, Copy, CopyPath, ExpandAll, CollapseAll };
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | (m_GoTo.IsWindowEnabled() ? 0 : MF_GRAYED), GoTo, L"&Go to Process");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, Copy, L"&Copy");
	menu.AppendMenu(MF_STRING, CopyPath, L"Copy Group &Path");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ExpandAll, L"&Expand All");
	menu.AppendMenu(MF_STRING, CollapseAll, L"C&ollapse All");
	// a read may end while the menu is open and take the row: copied first
	std::wstring text, path = m_Groups[row->Group].Path;
	for (int c = 0; c < (int)Column::_Count; c++)
		text += (c ? L"\t" : L"") + GetText(*row, (Column)c);
	switch (::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, m_hWnd, nullptr)) {
		case GoTo: GoToProcess(); break;
		case Copy: ClipboardHelper::CopyText(m_hWnd, text.c_str()); break;
		case CopyPath: ClipboardHelper::CopyText(m_hWnd, path.c_str()); break;
		case ExpandAll: m_Tree.ExpandAll(); break;
		case CollapseAll:
			m_Tree.CollapseAll();
			// the top level stays in view
			if (auto root = m_Tree.GetChildItem(TLV_ROOT))
				m_Tree.Expand(root);
			break;
	}
}

LRESULT CWslCgroupsPage::OnShowProcesses(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// Fill reads the old groups' paths before it takes the new ones: a copy
	Fill(std::vector<WslCgroupNode>(m_Groups));
	UpdateButtons();
	return 0;
}

LRESULT CWslCgroupsPage::OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	GoToProcess();
	return 0;
}

LRESULT CWslCgroupsPage::OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Read();
	return 0;
}
