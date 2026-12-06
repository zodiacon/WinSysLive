#pragma once

#include <VirtualListView.h>
#include <span>
#include <unordered_set>
#include "ColumnLayout.h"
#include "FilterBox.h"
#include "ListMenu.h"
#include "ListExport.h"
#include "Highlight.h"
#include "ViewBase.h"
#include "resource.h"
#include <ClipboardHelper.h>
#include <WTLHelper.h>
#include <DpiHelper.h>

// what a page of the WSL tab's lower pane shows, or why it's empty
enum class WslPageStatus { NoProcess, Waiting, Denied, Gone, Shown };

// what every page's row has: its highlight
struct WslPageRow {
	int NewTicks{ 0 }, ExitTicks{ 0 };
	bool Exited{ false };	// gone from the details: shown red for the highlight's ticks
};

//
// The lists of the WSL tab's lower pane (CWslThreadsPage, CWslFilesPage, CWslModulesPage): a list view with a filter box
// above it, the rows from the selected process's details (Apply: new ones green, gone ones red for the highlight's
// ticks), sorting, Copy and Copy <column>, the header's menu and the columns kept in a setting, and, with no rows, why
// (the status's text, drawn over the empty list). TRow derives from WslPageRow. T provides:
//	static std::span<ColumnLayout::ColumnDef const> Columns();
//	static std::wstring LoadLayout(); static void StoreLayout(std::wstring const& layout);	// the setting
//	std::wstring GetText(TRow const& row, int column) const;
//	int Compare(TRow const& r1, TRow const& r2, int column) const;	// 0: by the text
//	bool Before(TRow const& r1, TRow const& r2) const;	// the order until the user sorts
//	std::wstring KeyOf(TRow const& row) const;	// what's the same row from one refresh to the next
//	PCWSTR StatusText(WslPageStatus status) const;	// nullptr: none
// and may hide Merge, which takes a row's new values into the one kept (the Threads page's CPU).
//
template<typename T, typename TRow>
class CWslListPage :
	public CWindowImpl<T>,
	public CVirtualListView<T> {
public:
	// no rows, and why
	void Clear(WslPageStatus status) {
		m_All.clear();
		m_Rows.clear();
		m_Loaded = false;
		m_Status = status;
		if (m_List) {
			m_List.SetItemCount(0);
			// the status's text (DrawStatus) where the rows were
			m_List.Invalidate();
		}
	}
	void FocusFilter() {
		m_Filter.Focus();
	}
	void SetListFont(HFONT font) {
		m_List.SetFont(font);
		m_Filter.SetFont(font);
		m_List.GetHeader().Invalidate();
	}
	// no rows (none came, or they were cleared)
	bool IsEmpty() const {
		return m_All.empty();
	}
	bool CanCopy() const {
		return m_List.GetSelectedCount() > 0;
	}
	void Copy() {
		BOOL handled;
		OnCopy(0, ID_PAGE_COPY, nullptr, handled);
	}
	// the columns from this layout rather than the page's setting, and changes to them not saved: a property sheet's
	// page, on a thread of its own (the settings are the UI thread's). Before the page is created
	void UseColumns(std::wstring layout) {
		m_FixedLayout = std::move(layout);
	}
	// puts the column layout in its setting and saves it (also done when the page is destroyed)
	void SaveColumns() const {
		if (m_List && !m_FixedLayout)
			T::StoreLayout(ColumnLayout::Format(GetShownColumns(), T::Columns()));
	}

	// CVirtualListView
	CString GetColumnText(HWND, int row, int col) const {
		if (row >= (int)m_Rows.size())
			return L"";
		return Self()->GetText(m_Rows[row], this->GetColumnManager(m_List)->template GetColumnTag<int>(col)).c_str();
	}
	void DoSort(typename CVirtualListView<T>::SortInfo const* si) {
		auto selected = GetSelectedKey();
		auto column = this->GetColumnManager(m_List)->template GetColumnTag<int>(si->SortColumn);
		std::ranges::stable_sort(m_Rows, [&](TRow const& r1, TRow const& r2) {
			int result = Self()->Compare(r1, r2, column);
			if (result == 0)
				result = ::_wcsicmp(Self()->GetText(r1, column).c_str(), Self()->GetText(r2, column).c_str());
			return si->SortAscending ? result < 0 : result > 0;
			});
		Select(selected);
	}
	int GetSaveColumnRange(HWND, int&) const {
		// ShowRows restores the selection (by the row's key)
		return -1;
	}

	BEGIN_MSG_MAP(CWslListPage)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_SETFOCUS, OnSetFocus)
		MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
		COMMAND_HANDLER(IDC_PAGE_FILTER, EN_CHANGE, OnFilterChanged)
		COMMAND_ID_HANDLER(ID_PAGE_COPY, OnCopy)
		COMMAND_ID_HANDLER(ID_COLUMN_HIDE, OnHideColumn)
		COMMAND_ID_HANDLER(ID_COLUMN_RESET, OnResetColumns)
		COMMAND_ID_HANDLER(ID_VIEW_SELECTCOLUMNS, OnSelectColumns)
		NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnCustomDraw)
		NOTIFY_CODE_HANDLER(LVN_KEYDOWN, OnListKeyDown)
		CHAIN_MSG_MAP(CVirtualListView<T>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

	// the default Merge: the new values as they are
	void Merge(TRow& kept, TRow const& fresh, bool /*added*/) {
		kept = fresh;
	}

protected:
	// the rows the details have now: the kept ones take their values (Merge), new ones are highlighted (after the
	// first details), and the ones missing are shown as gone for a while
	void Apply(std::vector<TRow> const& fresh) {
		auto selected = GetSelectedKey();
		for (auto it = m_All.begin(); it != m_All.end(); ) {
			auto& row = it->second;
			if (row.NewTicks > 0)
				row.NewTicks--;
			if (row.Exited && --row.ExitTicks <= 0) {
				it = m_All.erase(it);
				continue;
			}
			++it;
		}
		std::unordered_set<std::wstring> live;
		for (auto& f : fresh) {
			auto key = Self()->KeyOf(f);
			live.insert(key);
			auto [it, added] = m_All.try_emplace(key);
			auto& row = it->second;
			int newTicks = added ? (m_Loaded ? Highlight::NewTicks() : 0) : row.NewTicks;
			Self()->Merge(row, f, added);
			row.NewTicks = newTicks;
			row.Exited = false;
			row.ExitTicks = 0;
		}
		for (auto& [key, row] : m_All)
			if (!row.Exited && !live.contains(key)) {
				row.Exited = true;
				row.ExitTicks = Highlight::ExitedTicks();
				row.NewTicks = 0;
			}
		m_Loaded = true;
		m_Status = WslPageStatus::Shown;
		ShowRows(selected);
	}

	T* Self() {
		return static_cast<T*>(this);
	}
	T const* Self() const {
		return static_cast<T const*>(this);
	}

	CListViewCtrl m_List;
	CFilterBox m_Filter;	// above the list
	WslPageStatus m_Status{ WslPageStatus::NoProcess };

private:
	LRESULT OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
		m_List.Create(this->m_hWnd, this->rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | LVS_REPORT | LVS_OWNERDATA |
			LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP);
		m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP | LVS_EX_INFOTIP);
		SuspendHookWhilePainting(m_List);
		m_Filter.Create(this->m_hWnd, IDC_PAGE_FILTER, 200, L"Filter (Ctrl+F)", m_List, [this](std::wstring const&) {
			ShowRows(GetSelectedKey());
			});
		SetColumns(ColumnLayout::Parse(m_FixedLayout ? *m_FixedLayout : T::LoadLayout(), T::Columns()));
		return 0;
	}

	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
		// the widths and the order also change by dragging in the header
		SaveColumns();
		bHandled = FALSE;
		return 0;
	}

	// the rows that match the filter, in the page's order, then sorted as the list is, with the selection kept
	void ShowRows(std::wstring const& selected) {
		m_Rows.clear();
		auto columns = m_Filter.GetText().empty() ? std::vector<ColumnLayout::ShownColumn>() : GetShownColumns();
		auto defs = T::Columns();
		for (auto& [key, row] : m_All)
			if (m_Filter.GetQuery().Matches(columns.size(), [&](size_t i) { return std::wstring_view(defs[columns[i].Id].Name); },
				[&](size_t i) { return Self()->GetText(row, columns[i].Id); }))
				m_Rows.push_back(row);
		std::ranges::sort(m_Rows, [this](TRow const& r1, TRow const& r2) { return Self()->Before(r1, r2); });
		m_List.SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
		if (auto si = this->GetSortInfo(m_List); si)
			DoSort(si);
		Select(selected);
		m_List.RedrawItems(m_List.GetTopIndex(), m_List.GetTopIndex() + m_List.GetCountPerPage());
		if (m_Rows.empty())
			m_List.Invalidate();
	}

	std::wstring GetSelectedKey() const {
		int selected = m_List.GetSelectedIndex();
		return selected >= 0 && selected < (int)m_Rows.size() ? Self()->KeyOf(m_Rows[selected]) : std::wstring();
	}

	void Select(std::wstring const& key) {
		// the list view keeps the selection by index, which new rows and sorting shift
		m_List.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
		if (key.empty())
			return;
		auto it = std::ranges::find_if(m_Rows, [&](auto& r) { return Self()->KeyOf(r) == key; });
		if (it != m_Rows.end())
			m_List.SetItemState((int)(it - m_Rows.begin()), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	}

	std::vector<ColumnLayout::ShownColumn> GetShownColumns() const {
		return ColumnLayout::GetShownColumns(m_List, this->GetColumnManager(m_List));
	}

	void SetColumns(std::vector<ColumnLayout::ShownColumn> const& columns) {
		this->ClearSort(m_List.m_hWnd);
		ColumnLayout::SetColumns(this->GetColumnManager(m_List), columns, T::Columns());
	}

	// with no rows, why: no process, waiting for the helper, not allowed, the process exited, or none
	void DrawStatus(HDC hdc) const {
		// over the empty list, below its header: the list view's own empty markup is asked for once and kept, so it
		// wouldn't follow the status
		if (!m_Rows.empty())
			return;
		// rows the filter hides: the empty list is the filter's
		if (m_Status == WslPageStatus::Shown && !m_All.empty())
			return;
		auto text = Self()->StatusText(m_Status);
		if (!text)
			return;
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

	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
		if (hdr->hwndFrom != m_List) {
			bHandled = FALSE;
			return 0;
		}
		auto cd = reinterpret_cast<NMLVCUSTOMDRAW*>(hdr);
		switch (cd->nmcd.dwDrawStage) {
			case CDDS_PREPAINT:
				return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
			case CDDS_POSTPAINT:
				DrawStatus(cd->nmcd.hdc);
				break;
			case CDDS_ITEMPREPAINT:
			{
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
				break;
			}
		}
		return CDRF_DODEFAULT;
	}

	LRESULT OnListKeyDown(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
		// Ctrl+C in a property sheet, which has no accelerators (in the main window the frame's takes it first)
		auto kd = reinterpret_cast<NMLVKEYDOWN*>(hdr);
		if (hdr->hwndFrom != m_List || kd->wVKey != 'C' || ::GetKeyState(VK_CONTROL) >= 0) {
			bHandled = FALSE;
			return 0;
		}
		Copy();
		return 0;
	}

	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
		CPoint pt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		auto column = ColumnLayout::HeaderColumnAt(m_List, this->GetColumnManager(m_List), pt);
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
			ListMenu::Track(menu, pt, TPM_RIGHTBUTTON, this->m_hWnd, nullptr, ID_PAGE_COPY);
			return 0;
		}
		m_MenuColumn = *column;
		CMenu menu;
		// the commands come to this page: through the frame, Select Columns would go to the active view (the tree)
		ListMenu::Track(ColumnLayout::PrepareHeaderMenu(menu, m_MenuColumn, T::Columns()), pt, TPM_RIGHTBUTTON, this->m_hWnd);
		return 0;
	}

	LRESULT OnHideColumn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		if (m_MenuColumn < 0 || T::Columns()[m_MenuColumn].Mandatory)
			return 0;
		auto columns = GetShownColumns();
		std::erase_if(columns, [&](auto& c) { return c.Id == m_MenuColumn; });
		m_MenuColumn = -1;
		ColumnsChanged(columns);
		return 0;
	}

	LRESULT OnResetColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		m_MenuColumn = -1;
		ColumnsChanged(ColumnLayout::Parse(L"", T::Columns()));
		return 0;
	}

	LRESULT OnSelectColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		if (auto columns = ColumnLayout::Select(this->m_hWnd, GetShownColumns(), T::Columns()))
			ColumnsChanged(*columns);
		return 0;
	}

	void ColumnsChanged(std::vector<ColumnLayout::ShownColumn> const& columns) {
		auto selected = GetSelectedKey();
		SetColumns(columns);
		SaveColumns();
		ShowRows(selected);
	}

	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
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

	LRESULT OnSetFocus(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
		m_List.SetFocus();
		return 0;
	}

	LRESULT OnEraseBkgnd(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
		return 1;	// the list covers the page
	}

	LRESULT OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		m_Filter.Changed();
		return 0;
	}

	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		if (int selected = m_List.GetSelectedIndex(); selected >= 0)
			ClipboardHelper::CopyText(this->m_hWnd, ListExport::RowText(m_List, selected).c_str());
		return 0;
	}

	std::unordered_map<std::wstring, TRow> m_All;	// by key: the live rows and the gone ones still shown
	std::vector<TRow> m_Rows;	// the matching ones, in display order
	bool m_Loaded{ false };	// details came: later rows are new
	std::optional<std::wstring> m_FixedLayout;	// UseColumns'
	int m_MenuColumn{ -1 };
};
