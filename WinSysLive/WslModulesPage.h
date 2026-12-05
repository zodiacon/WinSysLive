#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslModuleRow : WslPageRow {
	WinSys::WslModule Module;
	std::wstring Name;	// the path's file name
};

//
// The Modules page of the WSL tab's lower pane: the files the selected Linux process maps, from the helper's details
// (WinSys WslDetails::GetModules: /proc/<pid>/maps, a file's mappings together): its executable, the shared libraries,
// and data files such as locales. Each has its range (the lowest mapping's start to the highest's end), the bytes
// mapped, the mappings, whether any is code, and its path (deleted since it was mapped, as a library replaced by an
// update, says so). In base address order until sorted. The columns are kept in the WslModuleColumns setting.
//
class CWslModulesPage : public CWslListPage<CWslModulesPage, WslModuleRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslModulesPage", 0, COLOR_WINDOW)

	void Update(WinSys::WslDetails const& details);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslModuleRow const& row, int column) const;
	int Compare(WslModuleRow const& r1, WslModuleRow const& r2, int column) const;
	bool Before(WslModuleRow const& r1, WslModuleRow const& r2) const {
		return r1.Module.Base < r2.Module.Base;
	}
	std::wstring KeyOf(WslModuleRow const& row) const {
		return row.Module.Path;
	}
	PCWSTR StatusText(WslPageStatus status) const;

	BEGIN_MSG_MAP(CWslModulesPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Name, Base, Size, Mapped, Mappings, Kind, Path, Inode,
		_Count
	};
};
