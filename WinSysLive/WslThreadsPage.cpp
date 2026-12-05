#include "pch.h"
#include "resource.h"
#include "WslThreadsPage.h"
#include "FormatHelper.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslThreadsPage::Column order; the keys are stored in the WslThreadColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"TID", L"Tid", 70, LVCFMT_RIGHT, true, true },
		{ L"Name", L"Name", 140, LVCFMT_LEFT, true },
		{ L"State", L"State", 90, LVCFMT_LEFT, true },
		{ L"CPU (%)", L"Cpu", 65, LVCFMT_RIGHT, true },
		{ L"CPU Time", L"CpuTime", 90, LVCFMT_RIGHT, true },
		{ L"User Time", L"UserTime", 90, LVCFMT_RIGHT, false },
		{ L"System Time", L"SystemTime", 90, LVCFMT_RIGHT, false },
		{ L"Priority", L"Priority", 60, LVCFMT_RIGHT, true },
		{ L"Nice", L"Nice", 50, LVCFMT_RIGHT, true },
		{ L"Policy", L"Policy", 90, LVCFMT_LEFT, true },
		{ L"Processor", L"Processor", 70, LVCFMT_RIGHT, true },
		{ L"Wait Channel", L"WaitChannel", 180, LVCFMT_LEFT, true },
		{ L"Start Time", L"StartTime", 150, LVCFMT_LEFT, true },
	};
}

std::span<ColumnLayout::ColumnDef const> CWslThreadsPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslThreadsPage::LoadLayout() {
	return AppSettings::Get().WslThreadColumns();
}

void CWslThreadsPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslThreadColumns(layout);
	settings.Save();
}

void CWslThreadsPage::Clear(WslPageStatus status) {
	m_PrevTotalTicks = m_TotalDelta = 0;
	CWslListPage::Clear(status);
}

void CWslThreadsPage::Update(WslDetails const& details, uint64_t cpuTotalTicks, uint32_t clockTicks, double uptime, int64_t readTime) {
	if (details.ThreadsAccess != WslAccess::Ok) {
		Clear(details.ThreadsAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	m_ClockTicks = std::max(1u, clockTicks);
	m_TotalDelta = m_PrevTotalTicks && cpuTotalTicks > m_PrevTotalTicks ? cpuTotalTicks - m_PrevTotalTicks : 0;
	m_PrevTotalTicks = cpuTotalTicks;
	std::vector<WslThreadRow> rows;
	rows.reserve(details.Threads.size());
	for (auto& t : details.Threads) {
		WslThreadRow row;
		row.Thread = t;
		row.Ticks = t.UserTicks + t.SystemTicks;
		WslProcess p;
		p.StartTicks = t.StartTicks;
		row.StartTime = p.StartTime(uptime, readTime, m_ClockTicks);
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

void CWslThreadsPage::Merge(WslThreadRow& kept, WslThreadRow const& fresh, bool added) {
	// the CPU since the previous details; nothing for a thread seen the first time
	float cpu = added ? -1.0f : m_TotalDelta && fresh.Ticks >= kept.Ticks ? 100.0f * float(fresh.Ticks - kept.Ticks) / m_TotalDelta : 0;
	auto start = added ? fresh.StartTime : kept.StartTime;	// computed once: the uptime's rounding would move it
	kept = fresh;
	kept.Cpu = cpu;
	kept.StartTime = start;
}

std::wstring CWslThreadsPage::GetText(WslThreadRow const& row, int column) const {
	auto& t = row.Thread;
	switch ((Column)column) {
		case Column::Tid: return std::to_wstring(t.Tid);
		case Column::Name: return t.Name;
		case Column::State: return row.Exited ? L"Exited" : WslProtocol::StateName(t.State);
		case Column::Cpu: return row.Cpu >= 0.005f ? std::format(L"{:.2f}", row.Cpu) : L"";
		case Column::CpuTime: return FormatHelper::FormatTimeSpan(int64_t(row.Ticks * 10'000'000 / m_ClockTicks));
		case Column::UserTime: return FormatHelper::FormatTimeSpan(int64_t(t.UserTicks * 10'000'000 / m_ClockTicks));
		case Column::SystemTime: return FormatHelper::FormatTimeSpan(int64_t(t.SystemTicks * 10'000'000 / m_ClockTicks));
		case Column::Priority: return std::to_wstring(t.Priority);
		case Column::Nice: return std::to_wstring(t.Nice);
		case Column::Policy: return WslProtocol::PolicyName(t.Policy);
		case Column::Processor: return std::to_wstring(t.Processor);
		case Column::WaitChannel: return t.WaitChannel;
		case Column::StartTime: return row.StartTime ? FormatHelper::FormatDateTime(row.StartTime) : L"";
	}
	return L"";
}

int CWslThreadsPage::Compare(WslThreadRow const& r1, WslThreadRow const& r2, int column) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	auto& t1 = r1.Thread;
	auto& t2 = r2.Thread;
	switch ((Column)column) {
		case Column::Tid: return compare(t1.Tid, t2.Tid);
		case Column::Cpu: return compare(r1.Cpu, r2.Cpu);
		case Column::CpuTime: return compare(r1.Ticks, r2.Ticks);
		case Column::UserTime: return compare(t1.UserTicks, t2.UserTicks);
		case Column::SystemTime: return compare(t1.SystemTicks, t2.SystemTicks);
		case Column::Priority: return compare(t1.Priority, t2.Priority);
		case Column::Nice: return compare(t1.Nice, t2.Nice);
		case Column::Processor: return compare(t1.Processor, t2.Processor);
		case Column::StartTime: return compare(r1.StartTime, r2.StartTime);
	}
	return 0;
}

PCWSTR CWslThreadsPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process (or one of its threads) above.";
		case WslPageStatus::Waiting: return L"Reading the process's threads...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's threads.";
		case WslPageStatus::Gone: return L"The process exited.";
	}
	return nullptr;
}
