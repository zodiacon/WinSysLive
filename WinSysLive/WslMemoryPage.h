#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslRegionRow : WslPageRow {
	WinSys::WslRegion Region;
};

//
// The Memory page of a Linux process's property sheet: its memory regions, from the helper's details (WinSys
// WslDetails::Regions: /proc/<pid>/smaps), by address until sorted: each one's range and protection, what it is (a
// file's mapping, the heap, a stack, anonymous memory, the kernel's vDSO pages), how much of it is resident, private,
// shared, its proportional share (PSS) and swapped out, and its path and flags. Read only while the page is shown (a
// big process's smaps is thousands of lines). The columns are kept in the WslMemoryColumns setting.
//
class CWslMemoryPage : public CWslListPage<CWslMemoryPage, WslRegionRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslMemoryPage", 0, COLOR_WINDOW)

	void Update(WinSys::WslDetails const& details);
	// what a region is: "File", "Heap", "Stack", "Anonymous", "Shared", "Kernel"
	[[nodiscard]] static PCWSTR TypeOf(WinSys::WslMapping const& m);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslRegionRow const& row, int column) const;
	int Compare(WslRegionRow const& r1, WslRegionRow const& r2, int column) const;
	bool Before(WslRegionRow const& r1, WslRegionRow const& r2) const {
		return r1.Region.Mapping.Start < r2.Region.Mapping.Start;
	}
	std::wstring KeyOf(WslRegionRow const& row) const {
		return std::to_wstring(row.Region.Mapping.Start);
	}
	PCWSTR StatusText(WslPageStatus status) const;

	BEGIN_MSG_MAP(CWslMemoryPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Address, Size, Protection, Type, Resident, Private, Shared, Pss, Swap, Locked, Path, Offset, Inode, Flags,
		_Count
	};
};
