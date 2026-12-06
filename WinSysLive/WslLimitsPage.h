#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslLimitRow : WslPageRow {
	WinSys::WslLimit Limit;
	size_t Index{ 0 };	// its place in /proc/<pid>/limits
};

//
// The Limits page of a Linux process's property sheet: its resource limits (WinSys WslDetails::Limits, /proc/<pid>/limits:
// the limit, its soft and hard values as the kernel writes them, and the units), in the kernel's order until sorted (the
// numbers as numbers, "unlimited" above them all). The columns are kept in the WslLimitsColumns setting.
//
class CWslLimitsPage : public CWslListPage<CWslLimitsPage, WslLimitRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslLimitsPage", 0, COLOR_WINDOW)

	void Update(WinSys::WslDetails const& details);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslLimitRow const& row, int column) const;
	int Compare(WslLimitRow const& r1, WslLimitRow const& r2, int column) const;
	bool Before(WslLimitRow const& r1, WslLimitRow const& r2) const {
		return r1.Index < r2.Index;
	}
	std::wstring KeyOf(WslLimitRow const& row) const {
		return row.Limit.Name;
	}
	PCWSTR StatusText(WslPageStatus status) const;

	BEGIN_MSG_MAP(CWslLimitsPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Name, Soft, Hard, Units,
		_Count
	};
};
