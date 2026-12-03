#pragma once

#include <functional>

//
// What the lists' context menus do for every list, where the menu is tracked rather than in each view: the frame's
// IMainFrame::ShowContextMenu does it for every tab's menus, and the lower pane's pages call Track themselves.
//  - Copy <column>: a row menu gets it for the cell it was opened on, and it copies that cell's text alone. The cell is
//    the list view's under the menu's point (a TreeListView's inner list too, whose column 0 the TreeListView draws, so
//    its text comes from TreeColumn); none (a header, a tree, empty space, an empty cell) adds no item.
//  - Size All Columns to Fit (ID_COLUMN_SIZEALLTOFIT, the header menu's): the list whose header the menu was opened on
//    sizes its shown columns to their contents and headers (SizeAllToFit).
//
namespace ListMenu {
	// column 0's text of a TreeListView's inner list's row (IView::GetTreeColumnText); nullopt for other lists
	using TreeColumn = std::function<std::optional<std::wstring>(HWND hList, int row)>;

	struct Cell {
		HWND List;
		int Row, Column;
		std::wstring Header;	// the column's
		std::wstring Text;
	};

	// the list view (in the details view) under pt, in screen coordinates
	HWND ListAt(POINT pt);
	// the list's cell with text at pt, in screen coordinates
	std::optional<Cell> CellAt(HWND hList, POINT pt, TreeColumn const& treeColumn = nullptr);
	// the item's text: "Copy <header>", its ampersands doubled
	std::wstring CopyItemText(std::wstring const& header);

	// Each shown column (not zero-width) as wide as its widest text or its header. A column with no text (one drawn by
	// its owner: a graph, a TreeListView's tree column) keeps its width
	void SizeAllToFit(HWND hList);

	// TrackPopupMenuEx with Copy <column> for the cell under pt, after the menu's Copy (copyId) or, with none, at its end
	// after a separator; the item is gone again once the menu closes. Copy <column> and Size All Columns to Fit are done
	// here (and return 0 with TPM_RETURNCMD); another command is returned with TPM_RETURNCMD, else posted to owner as
	// the menu would
	BOOL Track(HMENU menu, POINT pt, UINT flags, HWND owner, TreeColumn const& treeColumn = nullptr, UINT copyId = ID_EDIT_COPY);
}
