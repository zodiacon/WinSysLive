#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslFileRow : WslPageRow {
	WinSys::WslFileDescriptor File;
};

//
// The File Descriptors page of the WSL tab's lower pane: the selected Linux process's open file descriptors, from the
// helper's details (WinSys WslDetails::Files: ls -l of /proc/<pid>/fd, with each one's fdinfo): the descriptor, its
// type, what it refers to (a path, socket:[inode], pipe:[inode], anon_inode:[eventfd]...), its open flags and position,
// and a socket's or pipe's inode. A descriptor opened again on another file is a new row. The columns are kept in the
// WslFileColumns setting.
//
class CWslFilesPage : public CWslListPage<CWslFilesPage, WslFileRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslFilesPage", 0, COLOR_WINDOW)

	void Update(WinSys::WslDetails const& details);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslFileRow const& row, int column) const;
	int Compare(WslFileRow const& r1, WslFileRow const& r2, int column) const;
	bool Before(WslFileRow const& r1, WslFileRow const& r2) const {
		return r1.File.Fd < r2.File.Fd;
	}
	std::wstring KeyOf(WslFileRow const& row) const {
		return std::to_wstring(row.File.Fd) + L'|' + row.File.Target;
	}
	PCWSTR StatusText(WslPageStatus status) const;

	BEGIN_MSG_MAP(CWslFilesPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Fd, Type, Name, Flags, Position, Inode,
		_Count
	};
};
