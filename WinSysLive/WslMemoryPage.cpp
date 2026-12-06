#include "pch.h"
#include "resource.h"
#include "WslMemoryPage.h"
#include "FormatHelper.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslMemoryPage::Column order; the keys are stored in the WslMemoryColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Address", L"Address", 130, LVCFMT_RIGHT, true, true },
		{ L"Size", L"Size", 90, LVCFMT_RIGHT, true },
		{ L"Protection", L"Protection", 75, LVCFMT_LEFT, true },
		{ L"Type", L"Type", 80, LVCFMT_LEFT, true },
		{ L"Resident", L"Resident", 85, LVCFMT_RIGHT, true },
		{ L"Private", L"Private", 85, LVCFMT_RIGHT, true },
		{ L"Shared", L"Shared", 85, LVCFMT_RIGHT, true },
		{ L"PSS", L"Pss", 80, LVCFMT_RIGHT, false },
		{ L"Swap", L"Swap", 75, LVCFMT_RIGHT, true },
		{ L"Locked", L"Locked", 75, LVCFMT_RIGHT, false },
		{ L"Path", L"Path", 360, LVCFMT_LEFT, true },
		{ L"Offset", L"Offset", 90, LVCFMT_RIGHT, false },
		{ L"Inode", L"Inode", 80, LVCFMT_RIGHT, false },
		{ L"Flags", L"Flags", 160, LVCFMT_LEFT, false },
	};

	// a size in K, empty when zero (most regions have no swap, no locked pages)
	std::wstring SizeText(uint64_t bytes) {
		return bytes ? FormatHelper::FormatSize(bytes) : L"";
	}
}

std::span<ColumnLayout::ColumnDef const> CWslMemoryPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslMemoryPage::LoadLayout() {
	return AppSettings::Get().WslMemoryColumns();
}

void CWslMemoryPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslMemoryColumns(layout);
	settings.Save();
}

PCWSTR CWslMemoryPage::TypeOf(WslMapping const& m) {
	if (m.Inode)
		return L"File";
	if (m.Path == L"[heap]")
		return L"Heap";
	// the main thread's "[stack]"; a thread's own ("[stack:1234]" on old kernels) is anonymous on new ones
	if (m.Path.starts_with(L"[stack"))
		return L"Stack";
	if (m.Path == L"[vdso]" || m.Path == L"[vvar]" || m.Path == L"[vvar_vclock]" || m.Path == L"[vsyscall]")
		return L"Kernel";
	if (m.Protection.size() == 4 && m.Protection[3] == L's')
		return L"Shared";
	return L"Anonymous";
}

void CWslMemoryPage::Update(WslDetails const& details) {
	if (details.MemoryAccess != WslAccess::Ok) {
		Clear(details.MemoryAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	std::vector<WslRegionRow> rows;
	rows.reserve(details.Regions.size());
	for (auto& r : details.Regions) {
		WslRegionRow row;
		row.Region = r;
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

std::wstring CWslMemoryPage::GetText(WslRegionRow const& row, int column) const {
	auto& r = row.Region;
	auto& m = r.Mapping;
	switch ((Column)column) {
		case Column::Address: return std::format(L"0x{:X}", m.Start);
		case Column::Size: return FormatHelper::FormatSize(m.End - m.Start);
		case Column::Protection: return m.Protection;
		case Column::Type: return TypeOf(m);
		case Column::Resident: return SizeText(r.Rss);
		case Column::Private: return SizeText(r.Private());
		case Column::Shared: return SizeText(r.Shared());
		case Column::Pss: return SizeText(r.Pss);
		case Column::Swap: return SizeText(r.Swap);
		case Column::Locked: return SizeText(r.Locked);
		case Column::Path: return m.Deleted ? m.Path + L" (deleted)" : m.Path;
		case Column::Offset: return m.Inode ? std::format(L"0x{:X}", m.Offset) : L"";
		case Column::Inode: return m.Inode ? std::to_wstring(m.Inode) : L"";
		case Column::Flags: return r.Flags;
	}
	return L"";
}

int CWslMemoryPage::Compare(WslRegionRow const& r1, WslRegionRow const& r2, int column) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	auto& a = r1.Region;
	auto& b = r2.Region;
	switch ((Column)column) {
		case Column::Address: return compare(a.Mapping.Start, b.Mapping.Start);
		case Column::Size: return compare(a.Mapping.End - a.Mapping.Start, b.Mapping.End - b.Mapping.Start);
		case Column::Resident: return compare(a.Rss, b.Rss);
		case Column::Private: return compare(a.Private(), b.Private());
		case Column::Shared: return compare(a.Shared(), b.Shared());
		case Column::Pss: return compare(a.Pss, b.Pss);
		case Column::Swap: return compare(a.Swap, b.Swap);
		case Column::Locked: return compare(a.Locked, b.Locked);
		case Column::Offset: return compare(a.Mapping.Offset, b.Mapping.Offset);
		case Column::Inode: return compare(a.Mapping.Inode, b.Mapping.Inode);
	}
	return 0;
}

PCWSTR CWslMemoryPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process.";
		case WslPageStatus::Waiting: return L"Reading the process's memory regions...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's memory regions.";
		case WslPageStatus::Gone: return L"The process exited.";
		case WslPageStatus::Shown: return L"No memory regions (a kernel thread or a zombie has none).";
	}
	return nullptr;
}
