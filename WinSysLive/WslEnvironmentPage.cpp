#include "pch.h"
#include "resource.h"
#include "WslEnvironmentPage.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslEnvironmentPage::Column order; the keys are stored in the WslEnvironmentColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Name", L"Name", 200, LVCFMT_LEFT, true, true },
		{ L"Value", L"Value", 500, LVCFMT_LEFT, true },
	};
}

std::span<ColumnLayout::ColumnDef const> CWslEnvironmentPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslEnvironmentPage::LoadLayout() {
	return AppSettings::Get().WslEnvironmentColumns();
}

void CWslEnvironmentPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslEnvironmentColumns(layout);
	settings.Save();
}

void CWslEnvironmentPage::Update(WslDetails const& details) {
	if (details.EnvironmentAccess != WslAccess::Ok) {
		Clear(details.EnvironmentAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	std::vector<WslVariableRow> rows;
	rows.reserve(details.Environment.size());
	for (size_t i = 0; i < details.Environment.size(); i++) {
		WslVariableRow row;
		row.Name = details.Environment[i].first;
		row.Value = details.Environment[i].second;
		row.Index = i;
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

std::wstring CWslEnvironmentPage::GetText(WslVariableRow const& row, int column) const {
	switch ((Column)column) {
		case Column::Name: return row.Name;
		case Column::Value:
		{
			// one line in the list
			auto value = row.Value;
			std::ranges::replace(value, L'\n', L' ');
			return value;
		}
	}
	return L"";
}

PCWSTR CWslEnvironmentPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process.";
		case WslPageStatus::Waiting: return L"Reading the process's environment...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's environment.";
		case WslPageStatus::Gone: return L"The process exited.";
		// a kernel thread has none, and a process may have overwritten its own (login does)
		case WslPageStatus::Shown: return L"No environment variables (a kernel thread has none; a process may clear its own).";
	}
	return nullptr;
}
