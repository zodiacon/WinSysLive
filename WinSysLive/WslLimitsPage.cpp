#include "pch.h"
#include "resource.h"
#include "WslLimitsPage.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslLimitsPage::Column order; the keys are stored in the WslLimitsColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Limit", L"Limit", 200, LVCFMT_LEFT, true, true },
		{ L"Soft", L"Soft Limit", 120, LVCFMT_RIGHT, true },
		{ L"Hard", L"Hard Limit", 120, LVCFMT_RIGHT, true },
		{ L"Units", L"Units", 90, LVCFMT_LEFT, true },
	};

	// "unlimited" above every number
	uint64_t LimitValue(std::wstring const& text) {
		return text == L"unlimited" ? UINT64_MAX : ::wcstoull(text.c_str(), nullptr, 10);
	}
}

std::span<ColumnLayout::ColumnDef const> CWslLimitsPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslLimitsPage::LoadLayout() {
	return AppSettings::Get().WslLimitsColumns();
}

void CWslLimitsPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslLimitsColumns(layout);
	settings.Save();
}

void CWslLimitsPage::Update(WslDetails const& details) {
	if (details.StatusAccess != WslAccess::Ok) {
		Clear(details.StatusAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	std::vector<WslLimitRow> rows;
	rows.reserve(details.Limits.size());
	for (size_t i = 0; i < details.Limits.size(); i++) {
		WslLimitRow row;
		row.Limit = details.Limits[i];
		row.Index = i;
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

std::wstring CWslLimitsPage::GetText(WslLimitRow const& row, int column) const {
	switch ((Column)column) {
		case Column::Name: return row.Limit.Name;
		case Column::Soft: return row.Limit.Soft;
		case Column::Hard: return row.Limit.Hard;
		case Column::Units: return row.Limit.Units;
	}
	return L"";
}

int CWslLimitsPage::Compare(WslLimitRow const& r1, WslLimitRow const& r2, int column) const {
	switch ((Column)column) {
		case Column::Soft:
		case Column::Hard:
		{
			auto v1 = LimitValue(column == (int)Column::Soft ? r1.Limit.Soft : r1.Limit.Hard);
			auto v2 = LimitValue(column == (int)Column::Soft ? r2.Limit.Soft : r2.Limit.Hard);
			return v1 < v2 ? -1 : v2 < v1 ? 1 : 0;
		}
	}
	return 0;
}

PCWSTR CWslLimitsPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process.";
		case WslPageStatus::Waiting: return L"Reading the process's limits...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's limits.";
		case WslPageStatus::Gone: return L"The process exited.";
		case WslPageStatus::Shown: return L"No limits.";
	}
	return nullptr;
}
