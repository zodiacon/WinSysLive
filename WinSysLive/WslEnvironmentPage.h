#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslVariableRow : WslPageRow {
	std::wstring Name, Value;
	size_t Index{ 0 };	// its place in the process's environment
};

//
// The Environment page of a Linux process's property sheet: its environment variables, from the helper's details
// (WinSys WslDetails::Environment: /proc/<pid>/environ, the variables the process started with: what it set later in
// its own memory isn't there), in the process's order until sorted. A value with a line break shows it as a space. The
// columns are kept in the WslEnvironmentColumns setting.
//
class CWslEnvironmentPage : public CWslListPage<CWslEnvironmentPage, WslVariableRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslEnvironmentPage", 0, COLOR_WINDOW)

	void Update(WinSys::WslDetails const& details);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslVariableRow const& row, int column) const;
	int Compare(WslVariableRow const&, WslVariableRow const&, int) const {
		return 0;
	}
	bool Before(WslVariableRow const& r1, WslVariableRow const& r2) const {
		return r1.Index < r2.Index;
	}
	std::wstring KeyOf(WslVariableRow const& row) const {
		return row.Name;
	}
	PCWSTR StatusText(WslPageStatus status) const;

	BEGIN_MSG_MAP(CWslEnvironmentPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Name, Value,
		_Count
	};
};
