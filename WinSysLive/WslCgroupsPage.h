#pragma once

#include "WslTreePage.h"

//
// The Control Groups page of a distribution's sheet: the cgroup v2 hierarchy a running distribution sees (WinSys
// WslDistros::GetCgroups) in a tree from its root (CWslTreePage), with each group's own processes under it: the
// processes in it and below, tasks, memory, CPU time and limits. Groups without processes are muted.
//
class CWslCgroupsPage : public CWslTreePage<CWslCgroupsPage, WinSys::WslCgroupNode> {
public:
	explicit CWslCgroupsPage(WslDistroProperties const& props);

	// CWslTreePage
	static constexpr UINT NodeIcon = IDI_CGROUP;
	static constexpr PCWSTR SubjectText = L"control groups", CopyKeyText = L"Copy Group &Path";
	static std::span<WslTreeColumn const> Columns();
	static bool Query(std::wstring const& distro, std::vector<WinSys::WslCgroupNode>& nodes, std::wstring& error);
	static std::wstring KeyOf(WinSys::WslCgroupNode const& g) {
		return g.Path;
	}
	static uint32_t PidOf(WinSys::WslCgroupProcess const& p) {
		return p.Pid;
	}
	static bool IsMuted(WinSys::WslCgroupNode const& g) {
		return g.TotalProcesses == 0;
	}
	std::wstring GetNodeText(WinSys::WslCgroupNode const& g, int column) const;
	std::wstring GetProcessText(WinSys::WslCgroupProcess const& p, int column) const;
	int CompareNodes(WinSys::WslCgroupNode const& x, WinSys::WslCgroupNode const& y, int column) const;
	int CompareProcesses(WinSys::WslCgroupProcess const& x, WinSys::WslCgroupProcess const& y, int column) const;
	std::wstring StatusText() const;

private:
	enum class Column { Name, Pid, Processes, Tasks, Memory, MemoryLimit, PeakMemory, Swap, CpuTime, CpuWeight, CpuLimit, TaskLimit, State, Controllers, _Count };
};
