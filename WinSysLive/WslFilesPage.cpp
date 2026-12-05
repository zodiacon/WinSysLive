#include "pch.h"
#include "resource.h"
#include "WslFilesPage.h"
#include "FormatHelper.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslFilesPage::Column order; the keys are stored in the WslFileColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"FD", L"Fd", 50, LVCFMT_RIGHT, true, true },
		{ L"Type", L"Type", 110, LVCFMT_LEFT, true },
		{ L"Name", L"Name", 420, LVCFMT_LEFT, true },
		{ L"Flags", L"Flags", 220, LVCFMT_LEFT, true },
		{ L"Position", L"Position", 90, LVCFMT_RIGHT, true },
		{ L"Inode", L"Inode", 90, LVCFMT_RIGHT, false },
	};
}

std::span<ColumnLayout::ColumnDef const> CWslFilesPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslFilesPage::LoadLayout() {
	return AppSettings::Get().WslFileColumns();
}

void CWslFilesPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslFileColumns(layout);
	settings.Save();
}

void CWslFilesPage::Update(WslDetails const& details) {
	if (details.FilesAccess != WslAccess::Ok) {
		Clear(details.FilesAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	std::vector<WslFileRow> rows;
	rows.reserve(details.Files.size());
	for (auto& f : details.Files) {
		WslFileRow row;
		row.File = f;
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

std::wstring CWslFilesPage::GetText(WslFileRow const& row, int column) const {
	auto& f = row.File;
	switch ((Column)column) {
		case Column::Fd: return std::to_wstring(f.Fd);
		case Column::Type: return WslProtocol::FileTypeName(f.Type);
		case Column::Name: return f.Target;
		case Column::Flags: return f.HasInfo ? WslProtocol::FileFlagsText(f.Flags) : L"";
		// a file's (a socket's, a pipe's are 0)
		case Column::Position: return f.HasInfo && (f.Type == WslFileType::File || f.Position) ? FormatHelper::FormatNumber(f.Position) : L"";
		case Column::Inode: return f.Inode ? std::to_wstring(f.Inode) : L"";
	}
	return L"";
}

int CWslFilesPage::Compare(WslFileRow const& r1, WslFileRow const& r2, int column) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	switch ((Column)column) {
		case Column::Fd: return compare(r1.File.Fd, r2.File.Fd);
		case Column::Position: return compare(r1.File.Position, r2.File.Position);
		case Column::Inode: return compare(r1.File.Inode, r2.File.Inode);
	}
	return 0;
}

PCWSTR CWslFilesPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process (or one of its threads) above.";
		case WslPageStatus::Waiting: return L"Reading the process's file descriptors...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's file descriptors.";
		case WslPageStatus::Gone: return L"The process exited.";
		case WslPageStatus::Shown: return L"No open file descriptors.";
	}
	return nullptr;
}
