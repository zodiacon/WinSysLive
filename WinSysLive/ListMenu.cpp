#include "pch.h"
#include "ListMenu.h"
#include "resource.h"
#include <ClipboardHelper.h>
#include <DpiHelper.h>

namespace {
	std::wstring CellText(HWND hList, int row, int column) {
		// LVM_GETITEMTEXT asks an owner-data or callback list's owner, as painting does; grow until the text fits
		for (int size = 256; size <= (1 << 20); size *= 4) {
			std::wstring text(size, L'\0');
			LVITEM item{};
			item.iSubItem = column;
			item.pszText = text.data();
			item.cchTextMax = size;
			auto len = (int)::SendMessage(hList, LVM_GETITEMTEXT, row, (LPARAM)&item);
			if (len < size - 1) {
				text.resize(len);
				return text;
			}
		}
		return L"";
	}

	std::wstring HeaderText(HWND hList, int column) {
		WCHAR text[128]{};
		LVCOLUMN lvc{ LVCF_TEXT };
		lvc.pszText = text;
		lvc.cchTextMax = _countof(text);
		::SendMessage(hList, LVM_GETCOLUMN, column, (LPARAM)&lvc);
		return text;
	}

	bool IsClass(HWND hWnd, PCWSTR name) {
		WCHAR className[32];
		return hWnd && ::GetClassName(hWnd, className, _countof(className)) && ::_wcsicmp(className, name) == 0;
	}

	// the list view whose header is under pt, for the header's menu
	HWND HeaderListAt(POINT pt) {
		auto hWnd = ::WindowFromPoint(pt);
		if (IsClass(hWnd, WC_HEADER))
			hWnd = ::GetParent(hWnd);
		return IsClass(hWnd, WC_LISTVIEW) ? hWnd : nullptr;
	}
}

HWND ListMenu::ListAt(POINT pt) {
	auto hList = ::WindowFromPoint(pt);
	// only in the details view, whose cells are columns
	if (!IsClass(hList, WC_LISTVIEW) || (::GetWindowLongPtr(hList, GWL_STYLE) & LVS_TYPEMASK) != LVS_REPORT)
		return nullptr;
	return hList;
}

std::optional<ListMenu::Cell> ListMenu::CellAt(HWND hList, POINT pt, TreeColumn const& treeColumn) {
	LVHITTESTINFO hti{};
	hti.pt = pt;
	::ScreenToClient(hList, &hti.pt);
	if (::SendMessage(hList, LVM_SUBITEMHITTEST, 0, (LPARAM)&hti) < 0 || hti.iItem < 0 || (hti.flags & LVHT_ONITEM) == 0)
		return std::nullopt;
	Cell cell{ hList, hti.iItem, hti.iSubItem };
	cell.Text = CellText(hList, cell.Row, cell.Column);
	if (cell.Text.empty() && cell.Column == 0 && treeColumn)
		if (auto text = treeColumn(hList, cell.Row))
			cell.Text = std::move(*text);
	cell.Header = HeaderText(hList, cell.Column);
	if (cell.Text.empty() || cell.Header.empty())
		return std::nullopt;
	return cell;
}

std::wstring ListMenu::CopyItemText(std::wstring const& header) {
	std::wstring text = L"Copy ";
	for (auto ch : header) {
		if (ch == L'&')
			text += L'&';
		text += ch;
	}
	return text;
}

void ListMenu::SizeAllToFit(HWND hList) {
	CListViewCtrl list(hList);
	auto header = list.GetHeader();
	int count = header.GetItemCount();
	// the rows in sight tell a column drawn by its owner (a graph, a TreeListView's tree): none has text in it
	int rows = list.GetItemCount(), top = list.GetTopIndex();
	int last = (std::min)(rows, top + (std::max)(list.GetCountPerPage(), 1) + 1);
	auto hasText = [&](int column) {
		if (rows == 0)
			return true;
		for (int row = top; row < last; row++)
			if (!CellText(hList, row, column).empty())
				return true;
		return false;
	};
	// the header's text and its margins, and its sort arrow (LVSCW_AUTOSIZE_USEHEADER would also do, but it stretches
	// the last column to the list's edge)
	CClientDC dc(header);
	auto oldFont = dc.SelectFont(header.GetFont());
	auto headerWidth = [&](int column) {
		WCHAR text[128]{};
		HDITEM hdi{ HDI_TEXT | HDI_FORMAT };
		hdi.pszText = text;
		hdi.cchTextMax = _countof(text);
		header.GetItem(column, &hdi);
		CSize size;
		dc.GetTextExtent(text, -1, &size);
		return size.cx + DpiHelper::Scale(14, hList) + ((hdi.fmt & (HDF_SORTUP | HDF_SORTDOWN)) ? DpiHelper::Scale(16, hList) : 0);
	};
	list.SetRedraw(FALSE);
	for (int i = 0; i < count; i++) {
		if (list.GetColumnWidth(i) == 0 || !hasText(i))
			continue;
		list.SetColumnWidth(i, LVSCW_AUTOSIZE);
		if (int width = headerWidth(i); width > list.GetColumnWidth(i))
			list.SetColumnWidth(i, width);
	}
	dc.SelectFont(oldFont);
	list.SetRedraw(TRUE);
	list.Invalidate();
	// a TreeListView draws its own header and rows over its inner list's widths
	if (auto parent = ::GetParent(hList); IsClass(parent, L"WC_TreeListView"))
		::InvalidateRect(parent, nullptr, TRUE);
}

BOOL ListMenu::Track(HMENU menu, POINT pt, UINT flags, HWND owner, TreeColumn const& treeColumn, UINT copyId) {
	std::optional<Cell> cell;
	if (auto hList = ListAt(pt))
		cell = CellAt(hList, pt, treeColumn);
	auto headerList = HeaderListAt(pt);

	bool separator = false;
	int position = -1;
	if (cell) {
		int count = ::GetMenuItemCount(menu);
		for (int i = 0; i < count && position < 0; i++)
			if (::GetMenuItemID(menu, i) == copyId)
				position = i + 1;
		if (position < 0) {
			position = count;
			if (count > 0) {
				::InsertMenu(menu, position++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
				separator = true;
			}
		}
		::InsertMenu(menu, position, MF_BYPOSITION | MF_STRING, ID_EDIT_COPYCELL, CopyItemText(cell->Header).c_str());
	}
	// Size All Columns to Fit needs the list whose header was clicked
	::EnableMenuItem(menu, ID_COLUMN_SIZEALLTOFIT, MF_BYCOMMAND | (headerList ? MF_ENABLED : MF_GRAYED));

	auto id = (UINT)::TrackPopupMenuEx(menu, flags | TPM_RETURNCMD, pt.x, pt.y, owner, nullptr);

	// the menu may be kept and shown again
	if (cell) {
		::DeleteMenu(menu, ID_EDIT_COPYCELL, MF_BYCOMMAND);
		if (separator)
			::DeleteMenu(menu, position - 1, MF_BYPOSITION);
	}

	switch (id) {
		case ID_EDIT_COPYCELL:
			ClipboardHelper::CopyText(owner, cell->Text.c_str());
			return (flags & TPM_RETURNCMD) ? 0 : TRUE;
		case ID_COLUMN_SIZEALLTOFIT:
			SizeAllToFit(headerList);
			return (flags & TPM_RETURNCMD) ? 0 : TRUE;
	}
	if (flags & TPM_RETURNCMD)
		return id;
	if (id)
		::PostMessage(owner, WM_COMMAND, MAKEWPARAM(id, 0), 0);
	return TRUE;
}
