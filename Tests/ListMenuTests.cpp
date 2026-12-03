#include "pch.h"
#include "TestFramework.h"
#include "..\WinSysLive\ListMenu.h"

//
// The lists' menus (WinSysLive\ListMenu.h) on a real list view in the details view: Copy <column>'s cell under a point
// (a TreeListView's column 0 from its owner, none on an empty cell or below the rows) and Size All Columns to Fit (a
// column with no text, as a graph's, and a hidden one keep their widths)
//

namespace {
	enum { Name, Path, Graph, Hidden, Session };

	struct ListWindow {
		ListWindow() {
			INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES };
			::InitCommonControlsEx(&icc);
			// off the screen and shown (a hidden list has no item rectangles)
			CRect rc(-3000, -3000, -3000 + 800, -3000 + 300);
			Parent.Create(L"STATIC", nullptr, &rc, nullptr, WS_POPUP, WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
			Parent.ShowWindow(SW_SHOWNOACTIVATE);
			CRect listRect(0, 0, 800, 300);
			List.Create(Parent, &listRect, nullptr, WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS);
			List.InsertColumn(Name, L"Name", LVCFMT_LEFT, 100);
			List.InsertColumn(Path, L"Image & Path", LVCFMT_LEFT, 40);
			List.InsertColumn(Graph, L"CPU History", LVCFMT_LEFT, 77);
			List.InsertColumn(Hidden, L"Hidden", LVCFMT_LEFT, 0);
			List.InsertColumn(Session, L"Terminal Services Session", LVCFMT_LEFT, 30);
			List.InsertItem(0, L"");	// column 0 drawn by a TreeListView
			List.SetItemText(0, Path, L"C:\\Windows\\System32\\svchost.exe -k netsvcs -p");
			List.InsertItem(1, L"explorer.exe");
			List.SetItemText(1, Path, L"C:\\Windows\\explorer.exe");
			List.SetItemText(1, Hidden, L"not shown");
			List.SetItemText(1, Session, L"1");
		}
		~ListWindow() {
			Parent.DestroyWindow();
		}

		// the middle of a cell, in screen coordinates
		POINT CellPoint(int row, int column) {
			CRect rc;
			List.GetSubItemRect(row, column, LVIR_BOUNDS, &rc);
			// column 0's rectangle is the whole row's
			if (column == 0)
				rc.right = rc.left + List.GetColumnWidth(0);
			auto pt = rc.CenterPoint();
			List.ClientToScreen(&pt);
			return pt;
		}

		int TextWidth(PCWSTR text) {
			CClientDC dc(List);
			auto old = dc.SelectFont(List.GetFont());
			CSize size;
			dc.GetTextExtent(text, -1, &size);
			dc.SelectFont(old);
			return size.cx;
		}

		CWindow Parent;
		CListViewCtrl List;
	};
}

TEST(ListMenu_CopyItemText) {
	CHECK_EQ(ListMenu::CopyItemText(L"Command Line"), std::wstring(L"Copy Command Line"));
	// a menu shows & as an access key: doubled
	CHECK_EQ(ListMenu::CopyItemText(L"Image & Path"), std::wstring(L"Copy Image && Path"));
}

TEST(ListMenu_CellAt) {
	ListWindow w;
	auto cell = ListMenu::CellAt(w.List, w.CellPoint(1, Path));
	CHECK(cell.has_value());
	if (!cell)
		return;
	CHECK_EQ(cell->Row, 1);
	CHECK_EQ(cell->Column, (int)Path);
	CHECK_EQ(cell->Text, std::wstring(L"C:\\Windows\\explorer.exe"));
	CHECK_EQ(cell->Header, std::wstring(L"Image & Path"));
	CHECK(cell->List == w.List.m_hWnd);

	cell = ListMenu::CellAt(w.List, w.CellPoint(1, Name));
	CHECK(cell && cell->Text == L"explorer.exe" && cell->Header == L"Name");
	// an empty cell, and below the rows: nothing to copy
	CHECK(!ListMenu::CellAt(w.List, w.CellPoint(1, Graph)));
	auto below = w.CellPoint(1, Path);
	below.y += 100;
	CHECK(!ListMenu::CellAt(w.List, below));

	// column 0 of a TreeListView's inner list: its text from the owner, for that list and row
	CHECK(!ListMenu::CellAt(w.List, w.CellPoint(0, Name)));
	HWND askedList = nullptr;
	int askedRow = -1;
	cell = ListMenu::CellAt(w.List, w.CellPoint(0, Name), [&](HWND hList, int row) -> std::optional<std::wstring> {
		askedList = hList;
		askedRow = row;
		return L"svchost.exe";
		});
	CHECK(cell && cell->Text == L"svchost.exe" && cell->Column == 0);
	CHECK(askedList == w.List.m_hWnd);
	CHECK_EQ(askedRow, 0);
}

TEST(ListMenu_SizeAllToFit) {
	ListWindow w;
	int graph = w.List.GetColumnWidth(Graph);
	// the path's column last on the right, where LVSCW_AUTOSIZE_USEHEADER would stretch it to the list's edge
	int order[] = { Name, Session, Graph, Hidden, Path };
	w.List.SetColumnOrderArray(_countof(order), order);
	ListMenu::SizeAllToFit(w.List);
	// the path's column takes its longest text
	int path = w.List.GetColumnWidth(Path);
	CHECK(path > w.TextWidth(L"C:\\Windows\\System32\\svchost.exe -k netsvcs -p"));
	CHECK(path < w.TextWidth(L"C:\\Windows\\System32\\svchost.exe -k netsvcs -p") + 40);
	// the name's shrinks to explorer.exe or its header, whichever is wider
	int name = w.List.GetColumnWidth(Name);
	CHECK(name < 100);
	CHECK(name > w.TextWidth(L"explorer.exe"));
	// no text: its width as it was; hidden: still hidden
	CHECK_EQ(w.List.GetColumnWidth(Graph), graph);
	CHECK_EQ(w.List.GetColumnWidth(Hidden), 0);
	// a header wider than the texts: the header's width
	CHECK(w.List.GetColumnWidth(Session) > w.TextWidth(L"Terminal Services Session"));
}
