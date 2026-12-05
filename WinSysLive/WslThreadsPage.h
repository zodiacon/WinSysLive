#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslThreadRow : WslPageRow {
	WinSys::WslThread Thread;
	float Cpu{ -1 };		// -1: not known yet (the thread's first details)
	uint64_t Ticks{ 0 };	// user and system
	int64_t StartTime{ 0 };	// FILETIME
};

//
// The Threads page of the WSL tab's lower pane: the threads of the selected Linux process, from the helper's details
// (WinSys WslDetails::Threads: each task's stat and wait channel). CPU is the thread's share of all of the VM's
// processors since the previous details, as in the tree. The wait channel is the kernel function a thread sleeps in,
// which only root sees (the helper runs as root). The columns are kept in the WslThreadColumns setting.
//
class CWslThreadsPage : public CWslListPage<CWslThreadsPage, WslThreadRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslThreadsPage", 0, COLOR_WINDOW)

	void Clear(WslPageStatus status);
	// the process's threads from its details; cpuTotalTicks: the frame's (all the VM's processors), clockTicks: the
	// distribution's ticks a second, uptime and readTime to make the start times
	void Update(WinSys::WslDetails const& details, uint64_t cpuTotalTicks, uint32_t clockTicks, double uptime, int64_t readTime);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslThreadRow const& row, int column) const;
	int Compare(WslThreadRow const& r1, WslThreadRow const& r2, int column) const;
	bool Before(WslThreadRow const& r1, WslThreadRow const& r2) const {
		return r1.Thread.Tid < r2.Thread.Tid;
	}
	std::wstring KeyOf(WslThreadRow const& row) const {
		return std::to_wstring(row.Thread.Tid) + L':' + std::to_wstring(row.Thread.StartTicks);
	}
	PCWSTR StatusText(WslPageStatus status) const;
	void Merge(WslThreadRow& kept, WslThreadRow const& fresh, bool added);

	BEGIN_MSG_MAP(CWslThreadsPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Tid, Name, State, Cpu, CpuTime, UserTime, SystemTime, Priority, Nice, Policy, Processor, WaitChannel, StartTime,
		_Count
	};

	uint64_t m_PrevTotalTicks{ 0 }, m_TotalDelta{ 0 };
	uint32_t m_ClockTicks{ 100 };
};
