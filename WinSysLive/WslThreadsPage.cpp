#include "pch.h"
#include "resource.h"
#include "WslThreadsPage.h"
#include "ListMenu.h"
#include "ListExport.h"
#include "Highlight.h"
#include "FormatHelper.h"
#include "ViewBase.h"
#include "AppSettings.h"
#include <ClipboardHelper.h>
#include <WTLHelper.h>
#include <DpiHelper.h>
#include <unordered_set>

using namespace WinSys;

namespace {
	// in CWslThreadsPage::Column order; the keys are stored in the WslThreadColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"TID", L"Tid", 70, LVCFMT_RIGHT, true, true },
		{ L"Name", L"Name", 140, LVCFMT_LEFT, true },
		{ L"State", L"State", 90, LVCFMT_LEFT, true },
		{ L"CPU (%)", L"Cpu", 65, LVCFMT_RIGHT, true },
		{ L"CPU Time", L"CpuTime", 90, LVCFMT_RIGHT, true },
		{ L"User Time", L"UserTime", 90, LVCFMT_RIGHT, false },
		{ L"System Time", L"SystemTime", 90, LVCFMT_RIGHT, false },
		{ L"Priority", L"Priority", 60, LVCFMT_RIGHT, true },
		{ L"Nice", L"Nice", 50, LVCFMT_RIGHT, true },
		{ L"Policy", L"Policy", 90, LVCFMT_LEFT, true },
		{ L"Processor", L"Processor", 70, LVCFMT_RIGHT, true },
		{ L"Wait Channel", L"WaitChannel", 180, LVCFMT_LEFT, true },
		{ L"Start Time", L"StartTime", 150, LVCFMT_LEFT, true },
	};
}

LRESULT CWslThreadsPage::OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	static_assert(_countof(s_Columns) == (int)Column::_Count);

	m_List.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | LVS_REPORT | LVS_OWNERDATA |
		LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP);
	m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP | LVS_EX_INFOTIP);
	SuspendHookWhilePainting(m_List);
	m_Filter.Create(m_hWnd, IDC_PAGE_FILTER, 200, L"Filter (Ctrl+F)", m_List, [this](std::wstring const&) {
		ShowRows(GetSelectedTid());
		});
	SetColumns(ColumnLayout::Parse(AppSettings::Get().WslThreadColumns(), s_Columns));
	return 0;
}

LRESULT CWslThreadsPage::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	// the widths and the order also change by dragging in the header
	SaveColumns();
	bHandled = FALSE;
	return 0;
}

void CWslThreadsPage::Clear(Status status) {
	m_Threads.clear();
	m_Rows.clear();
	m_PrevTotalTicks = 0;
	m_Loaded = false;
	m_Status = status;
	if (m_List) {
		// the status's text (DrawStatus) where the rows were
		m_List.SetItemCount(0);
		m_List.Invalidate();
	}
}

void CWslThreadsPage::Update(WslDetails const& details, uint64_t cpuTotalTicks, uint32_t clockTicks, double uptime, int64_t readTime) {
	if (details.ThreadsAccess != WslAccess::Ok) {
		Clear(details.ThreadsAccess == WslAccess::Gone ? Status::Gone : Status::Waiting);
		return;
	}
	auto selected = GetSelectedTid();
	m_ClockTicks = std::max(1u, clockTicks);
	uint64_t totalDelta = m_PrevTotalTicks && cpuTotalTicks > m_PrevTotalTicks ? cpuTotalTicks - m_PrevTotalTicks : 0;
	m_PrevTotalTicks = cpuTotalTicks;

	// the exited ones count down, and go
	for (auto it = m_Threads.begin(); it != m_Threads.end(); ) {
		auto& row = it->second.Last;
		if (row.NewTicks > 0)
			row.NewTicks--;
		if (row.Exited && --row.ExitTicks <= 0) {
			it = m_Threads.erase(it);
			continue;
		}
		++it;
	}
	std::unordered_set<Key, KeyHash> live;
	for (auto& t : details.Threads) {
		Key key{ t.Tid, t.StartTicks };
		live.insert(key);
		auto [it, inserted] = m_Threads.try_emplace(key);
		auto& state = it->second;
		auto& row = state.Last;
		auto ticks = t.UserTicks + t.SystemTicks;
		if (inserted) {
			row.NewTicks = m_Loaded ? Highlight::NewTicks() : 0;
			WslProcess p;
			p.StartTicks = t.StartTicks;
			row.StartTime = p.StartTime(uptime, readTime, m_ClockTicks);
		}
		else
			row.Cpu = totalDelta && ticks >= state.PrevTicks ? 100.0f * float(ticks - state.PrevTicks) / totalDelta : 0;
		state.PrevTicks = ticks;
		row.Thread = t;
	}
	for (auto& [key, state] : m_Threads)
		if (!state.Last.Exited && !live.contains(key)) {
			state.Last.Exited = true;
			state.Last.ExitTicks = Highlight::ExitedTicks();
			state.Last.NewTicks = 0;
		}
	m_Loaded = true;
	m_Status = Status::Shown;
	ShowRows(selected);
}

CString CWslThreadsPage::GetColumnText(HWND, int row, int col) const {
	if (row >= (int)m_Rows.size())
		return L"";
	return GetText(m_Rows[row], GetColumnManager(m_List)->GetColumnTag<Column>(col)).c_str();
}

std::wstring CWslThreadsPage::GetText(Row const& row, Column column) const {
	auto& t = row.Thread;
	switch (column) {
		case Column::Tid: return std::to_wstring(t.Tid);
		case Column::Name: return t.Name;
		case Column::State: return row.Exited ? L"Exited" : WslProtocol::StateName(t.State);
		case Column::Cpu: return row.Cpu >= 0.005f ? std::format(L"{:.2f}", row.Cpu) : L"";
		case Column::CpuTime: return FormatHelper::FormatTimeSpan(int64_t((t.UserTicks + t.SystemTicks) * 10'000'000 / m_ClockTicks));
		case Column::UserTime: return FormatHelper::FormatTimeSpan(int64_t(t.UserTicks * 10'000'000 / m_ClockTicks));
		case Column::SystemTime: return FormatHelper::FormatTimeSpan(int64_t(t.SystemTicks * 10'000'000 / m_ClockTicks));
		case Column::Priority: return std::to_wstring(t.Priority);
		case Column::Nice: return std::to_wstring(t.Nice);
		case Column::Policy: return WslProtocol::PolicyName(t.Policy);
		case Column::Processor: return std::to_wstring(t.Processor);
		case Column::WaitChannel: return t.WaitChannel;
		case Column::StartTime: return row.StartTime ? FormatHelper::FormatDateTime(row.StartTime) : L"";
	}
	return L"";
}

int CWslThreadsPage::GetSaveColumnRange(HWND, int&) const {
	// ShowRows restores the selection (by TID)
	return -1;
}

void CWslThreadsPage::DoSort(SortInfo const* si) {
	auto selected = GetSelectedTid();
	auto column = GetColumnManager(m_List)->GetColumnTag<Column>(si->SortColumn);
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	std::ranges::stable_sort(m_Rows, [&](Row const& r1, Row const& r2) {
		auto& t1 = r1.Thread;
		auto& t2 = r2.Thread;
		int result = 0;
		switch (column) {
			case Column::Tid: result = compare(t1.Tid, t2.Tid); break;
			case Column::Cpu: result = compare(r1.Cpu, r2.Cpu); break;
			case Column::CpuTime: result = compare(t1.UserTicks + t1.SystemTicks, t2.UserTicks + t2.SystemTicks); break;
			case Column::UserTime: result = compare(t1.UserTicks, t2.UserTicks); break;
			case Column::SystemTime: result = compare(t1.SystemTicks, t2.SystemTicks); break;
			case Column::Priority: result = compare(t1.Priority, t2.Priority); break;
			case Column::Nice: result = compare(t1.Nice, t2.Nice); break;
			case Column::Processor: result = compare(t1.Processor, t2.Processor); break;
			case Column::StartTime: result = compare(r1.StartTime, r2.StartTime); break;
			default: result = ::_wcsicmp(GetText(r1, column).c_str(), GetText(r2, column).c_str()); break;
		}
		return si->SortAscending ? result < 0 : result > 0;
		});
	SelectThread(selected);
}

void CWslThreadsPage::ShowRows(uint32_t selected) {
	m_Rows.clear();
	auto columns = m_Filter.GetText().empty() ? std::vector<ColumnLayout::ShownColumn>() : GetShownColumns();
	for (auto& [key, state] : m_Threads)
		if (Matches(state.Last, columns))
			m_Rows.push_back(state.Last);
	// in TID order until the user sorts
	std::ranges::sort(m_Rows, {}, [](Row const& r) { return r.Thread.Tid; });
	m_List.SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
	if (auto si = GetSortInfo(m_List); si)
		DoSort(si);
	SelectThread(selected);
	m_List.RedrawItems(m_List.GetTopIndex(), m_List.GetTopIndex() + m_List.GetCountPerPage());
}

bool CWslThreadsPage::Matches(Row const& row, std::vector<ColumnLayout::ShownColumn> const& columns) const {
	return m_Filter.GetQuery().Matches(columns.size(), [&](size_t i) { return std::wstring_view(s_Columns[columns[i].Id].Name); },
		[&](size_t i) { return GetText(row, (Column)columns[i].Id); });
}

uint32_t CWslThreadsPage::GetSelectedTid() const {
	int selected = m_List.GetSelectedIndex();
	return selected >= 0 && selected < (int)m_Rows.size() ? m_Rows[selected].Thread.Tid : 0;
}

void CWslThreadsPage::SelectThread(uint32_t tid) {
	// the list view keeps the selection by index, which new rows and sorting shift
	m_List.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	if (tid == 0)
		return;
	auto it = std::ranges::find_if(m_Rows, [=](auto& r) { return r.Thread.Tid == tid; });
	if (it != m_Rows.end())
		m_List.SetItemState((int)(it - m_Rows.begin()), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

LRESULT CWslThreadsPage::OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	if (hdr->hwndFrom != m_List) {
		bHandled = FALSE;
		return 0;
	}
	auto cd = reinterpret_cast<NMLVCUSTOMDRAW*>(hdr);
	if (cd->nmcd.dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
	if (cd->nmcd.dwDrawStage == CDDS_POSTPAINT) {
		DrawStatus(cd->nmcd.hdc);
		return CDRF_DODEFAULT;
	}
	if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
		auto index = (int)cd->nmcd.dwItemSpec;
		if (index >= 0 && index < (int)m_Rows.size()) {
			auto& row = m_Rows[index];
			bool dark = WTLHelper::IsDarkMode();
			// the tree's colors of new and exited processes
			if (row.Exited) {
				cd->clrTextBk = dark ? RGB(128, 0, 0) : RGB(255, 160, 160);
				cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
			}
			else if (row.NewTicks > 0) {
				cd->clrTextBk = dark ? RGB(0, 96, 0) : RGB(160, 255, 160);
				cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
			}
		}
	}
	return CDRF_DODEFAULT;
}

void CWslThreadsPage::DrawStatus(HDC hdc) const {
	// over the empty list, below its header: the list view's own empty markup is asked for once and kept, so it
	// wouldn't follow the status
	if (!m_Rows.empty())
		return;
	PCWSTR text = nullptr;
	switch (m_Status) {
		case Status::NoProcess: text = L"Select a Linux process (or one of its threads) above."; break;
		case Status::Waiting: text = L"Reading the process's threads..."; break;
		case Status::Gone: text = L"The process exited."; break;
		default: return;
	}
	CRect rc, header;
	m_List.GetClientRect(&rc);
	m_List.GetHeader().GetWindowRect(&header);
	rc.top += header.Height() + DpiHelper::Scale(12, m_List.m_hWnd);
	CDCHandle dc(hdc);
	auto old = dc.SelectFont(m_List.GetFont());
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(::GetSysColor(COLOR_GRAYTEXT));
	dc.DrawText(text, -1, &rc, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
	dc.SelectFont(old);
}

LRESULT CWslThreadsPage::OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	CPoint pt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
	auto column = ColumnLayout::HeaderColumnAt(m_List, GetColumnManager(m_List), pt);
	if (!column) {
		// a row's: Copy, and Copy <column> for the cell
		int selected = m_List.GetSelectedIndex();
		if (selected < 0) {
			bHandled = FALSE;
			return 0;
		}
		if (pt.x == -1 && pt.y == -1) {
			// from the keyboard: at the selected row
			CRect rc;
			m_List.GetItemRect(selected, &rc, LVIR_LABEL);
			m_List.ClientToScreen(&rc);
			pt = { rc.left, rc.bottom };
		}
		CMenu menu;
		menu.CreatePopupMenu();
		menu.AppendMenu(MF_STRING, ID_PAGE_COPY, L"&Copy\tCtrl+C");
		ListMenu::Track(menu, pt, TPM_RIGHTBUTTON, m_hWnd, nullptr, ID_PAGE_COPY);
		return 0;
	}
	m_MenuColumn = *column;
	CMenu menu;
	// the commands come to this page: through the frame, Select Columns would go to the active view (the tree)
	ListMenu::Track(ColumnLayout::PrepareHeaderMenu(menu, m_MenuColumn, s_Columns), pt, TPM_RIGHTBUTTON, m_hWnd);
	return 0;
}

std::vector<ColumnLayout::ShownColumn> CWslThreadsPage::GetShownColumns() const {
	return ColumnLayout::GetShownColumns(m_List, GetColumnManager(m_List));
}

void CWslThreadsPage::SetColumns(std::vector<ColumnLayout::ShownColumn> const& columns) {
	ClearSort(m_List.m_hWnd);
	ColumnLayout::SetColumns(GetColumnManager(m_List), columns, s_Columns);
}

void CWslThreadsPage::SaveColumns() const {
	if (!m_List)
		return;
	auto& settings = AppSettings::Get();
	settings.WslThreadColumns(ColumnLayout::Format(GetShownColumns(), s_Columns));
	settings.Save();
}

LRESULT CWslThreadsPage::OnHideColumn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (m_MenuColumn < 0 || s_Columns[m_MenuColumn].Mandatory)
		return 0;
	auto columns = GetShownColumns();
	std::erase_if(columns, [&](auto& c) { return c.Id == m_MenuColumn; });
	m_MenuColumn = -1;
	SetColumns(columns);
	SaveColumns();
	ShowRows(GetSelectedTid());
	return 0;
}

LRESULT CWslThreadsPage::OnResetColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_MenuColumn = -1;
	SetColumns(ColumnLayout::Parse(L"", s_Columns));
	SaveColumns();
	ShowRows(GetSelectedTid());
	return 0;
}

LRESULT CWslThreadsPage::OnSelectColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto columns = ColumnLayout::Select(m_hWnd, GetShownColumns(), s_Columns)) {
		SetColumns(*columns);
		SaveColumns();
		ShowRows(GetSelectedTid());
	}
	return 0;
}

LRESULT CWslThreadsPage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	if (m_List) {
		int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
		// the filter box keeps its height, the list takes the rest
		CWindow filter(m_Filter.GetHwnd());
		CRect rc;
		filter.GetWindowRect(&rc);
		filter.MoveWindow(0, 0, cx, rc.Height());
		m_List.MoveWindow(0, rc.Height(), cx, (std::max)(cy - rc.Height(), 0));
	}
	return 0;
}

LRESULT CWslThreadsPage::OnSetFocus(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	m_List.SetFocus();
	return 0;
}

LRESULT CWslThreadsPage::OnEraseBkgnd(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	return 1;	// the list covers the page
}

LRESULT CWslThreadsPage::OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_Filter.Changed();
	return 0;
}

LRESULT CWslThreadsPage::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (int selected = m_List.GetSelectedIndex(); selected >= 0)
		ClipboardHelper::CopyText(m_hWnd, ListExport::RowText(m_List, selected).c_str());
	return 0;
}
