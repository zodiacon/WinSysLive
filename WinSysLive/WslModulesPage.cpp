#include "pch.h"
#include "resource.h"
#include "WslModulesPage.h"
#include "FormatHelper.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslModulesPage::Column order; the keys are stored in the WslModuleColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Name", L"Name", 200, LVCFMT_LEFT, true, true },
		{ L"Base", L"Base", 130, LVCFMT_RIGHT, true },
		{ L"Size", L"Size", 90, LVCFMT_RIGHT, true },
		{ L"Mapped", L"Mapped", 90, LVCFMT_RIGHT, true },
		{ L"Mappings", L"Mappings", 70, LVCFMT_RIGHT, false },
		{ L"Kind", L"Kind", 60, LVCFMT_LEFT, true },
		{ L"Path", L"Path", 420, LVCFMT_LEFT, true },
		{ L"Inode", L"Inode", 90, LVCFMT_RIGHT, false },
	};
}

std::span<ColumnLayout::ColumnDef const> CWslModulesPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslModulesPage::LoadLayout() {
	return AppSettings::Get().WslModuleColumns();
}

void CWslModulesPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslModuleColumns(layout);
	settings.Save();
}

void CWslModulesPage::Update(WslDetails const& details) {
	if (details.MapsAccess != WslAccess::Ok) {
		Clear(details.MapsAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	std::vector<WslModuleRow> rows;
	for (auto& m : details.GetModules()) {
		WslModuleRow row;
		row.Module = std::move(m);
		auto slash = row.Module.Path.rfind(L'/');
		row.Name = slash == std::wstring::npos ? row.Module.Path : row.Module.Path.substr(slash + 1);
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

std::wstring CWslModulesPage::GetText(WslModuleRow const& row, int column) const {
	auto& m = row.Module;
	switch ((Column)column) {
		case Column::Name: return row.Name;
		case Column::Base: return std::format(L"0x{:X}", m.Base);
		case Column::Size: return FormatHelper::FormatSize(m.End - m.Base);
		case Column::Mapped: return FormatHelper::FormatSize(m.MappedBytes);
		case Column::Mappings: return std::to_wstring(m.Mappings);
		case Column::Kind: return m.Executable ? L"Code" : L"Data";
		case Column::Path: return m.Deleted ? m.Path + L" (deleted)" : m.Path;
		case Column::Inode: return std::to_wstring(m.Inode);
	}
	return L"";
}

int CWslModulesPage::Compare(WslModuleRow const& r1, WslModuleRow const& r2, int column) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	auto& m1 = r1.Module;
	auto& m2 = r2.Module;
	switch ((Column)column) {
		case Column::Base: return compare(m1.Base, m2.Base);
		case Column::Size: return compare(m1.End - m1.Base, m2.End - m2.Base);
		case Column::Mapped: return compare(m1.MappedBytes, m2.MappedBytes);
		case Column::Mappings: return compare(m1.Mappings, m2.Mappings);
		case Column::Inode: return compare(m1.Inode, m2.Inode);
	}
	return 0;
}

PCWSTR CWslModulesPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process (or one of its threads) above.";
		case WslPageStatus::Waiting: return L"Reading the process's mappings...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's mappings.";
		case WslPageStatus::Gone: return L"The process exited.";
		// a kernel thread, or a zombie
		case WslPageStatus::Shown: return L"No files mapped (a kernel thread or a zombie maps none).";
	}
	return nullptr;
}
