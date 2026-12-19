#include "pch.h"
#include "WslCgroupsPage.h"
#include "FormatHelper.h"

using namespace WinSys;

CWslCgroupsPage::CWslCgroupsPage(WslDistroProperties const& props) : CWslTreePage(props, L"Control Groups") {
}

std::span<WslTreeColumn const> CWslCgroupsPage::Columns() {
	static const WslTreeColumn columns[] = {
		{ L"Group / Process", 300, LVCFMT_LEFT }, { L"PID", 60, LVCFMT_RIGHT }, { L"Processes", 70, LVCFMT_RIGHT }, { L"Tasks", 50, LVCFMT_RIGHT },
		{ L"Memory", 75, LVCFMT_RIGHT }, { L"Memory Limit", 90, LVCFMT_RIGHT }, { L"Peak Memory", 90, LVCFMT_RIGHT }, { L"Swap", 70, LVCFMT_RIGHT },
		{ L"CPU Time", 95, LVCFMT_RIGHT }, { L"CPU Weight", 80, LVCFMT_RIGHT }, { L"CPU Limit", 100, LVCFMT_RIGHT }, { L"Task Limit", 70, LVCFMT_RIGHT },
		{ L"State", 80, LVCFMT_LEFT }, { L"Controllers", 220, LVCFMT_LEFT },
	};
	static_assert(_countof(columns) == (int)Column::_Count);
	return columns;
}

bool CWslCgroupsPage::Query(std::wstring const& distro, std::vector<WslCgroupNode>& nodes, std::wstring& error) {
	return WslDistros::GetCgroups(distro, nodes, error);
}

std::wstring CWslCgroupsPage::StatusText() const {
	auto empty = std::ranges::count_if(m_Nodes, [](auto& g) { return g.TotalProcesses == 0; });
	return std::format(L"{} groups ({} empty), {} processes", m_Nodes.size(), empty, m_Nodes.empty() ? 0 : m_Nodes[0].TotalProcesses);
}

int CWslCgroupsPage::CompareNodes(WslCgroupNode const& x, WslCgroupNode const& y, int c) const {
	auto column = (Column)c;
	switch (column) {
		case Column::Processes: return Compare(x.TotalProcesses, y.TotalProcesses);
		case Column::Tasks: return Compare(x.Tasks, y.Tasks);
		case Column::Memory: return Compare(x.Memory, y.Memory);
		case Column::MemoryLimit: return Compare(x.MemoryLimit.value_or(UINT64_MAX), y.MemoryLimit.value_or(UINT64_MAX));
		case Column::PeakMemory: return Compare(x.PeakMemory, y.PeakMemory);
		case Column::Swap: return Compare(x.Swap, y.Swap);
		case Column::CpuTime: return Compare(x.CpuMicroseconds, y.CpuMicroseconds);
		case Column::CpuWeight: return Compare(x.CpuWeight, y.CpuWeight);
		case Column::CpuLimit: return Compare(x.CpuLimit.value_or(1e9), y.CpuLimit.value_or(1e9));
		case Column::TaskLimit: return Compare(x.TaskLimit.value_or(UINT64_MAX), y.TaskLimit.value_or(UINT64_MAX));
		case Column::State: case Column::Controllers:
			return ::_wcsicmp(GetNodeText(x, c).c_str(), GetNodeText(y, c).c_str());
	}
	return 0;
}

int CWslCgroupsPage::CompareProcesses(WslCgroupProcess const& x, WslCgroupProcess const& y, int column) const {
	return (Column)column == Column::Name ? ::_wcsicmp(x.Name.c_str(), y.Name.c_str()) : 0;
}

std::wstring CWslCgroupsPage::GetProcessText(WslCgroupProcess const& p, int column) const {
	return (Column)column == Column::Name ? p.Name : (Column)column == Column::Pid ? std::to_wstring(p.Pid) : L"";
}

std::wstring CWslCgroupsPage::GetNodeText(WslCgroupNode const& g, int column) const {
	auto number = [](uint64_t n) { return n ? std::to_wstring(n) : std::wstring(); };
	switch ((Column)column) {
		case Column::Name: return g.Parent < 0 ? g.Path : g.Path.substr(g.Path.rfind(L'/') + 1);
		case Column::Processes: return number(g.TotalProcesses);
		case Column::Tasks: return number(g.Tasks);
		case Column::Memory: return FormatHelper::FormatBytes(g.Memory);
		case Column::MemoryLimit: return !g.MemoryLimit ? L"" : *g.MemoryLimit ? FormatHelper::FormatBytes(*g.MemoryLimit) : L"0";
		case Column::PeakMemory: return FormatHelper::FormatBytes(g.PeakMemory);
		case Column::Swap: return FormatHelper::FormatBytes(g.Swap);
		case Column::CpuTime: return g.CpuMicroseconds ? FormatHelper::FormatTimeSpan(int64_t(g.CpuMicroseconds * 10)) : L"";
		case Column::CpuWeight: return number(g.CpuWeight);
		case Column::CpuLimit: return g.CpuLimit ? std::format(L"{:.4g} {}", *g.CpuLimit, *g.CpuLimit == 1 ? L"processor" : L"processors") : L"";
		case Column::TaskLimit: return g.TaskLimit ? std::to_wstring(*g.TaskLimit) : L"";
		case Column::State:
		{
			std::wstring text = g.Frozen ? L"Frozen" : g.TotalProcesses == 0 ? L"Empty" : L"";
			if (!g.Type.empty() && g.Type != L"domain")
				text += (text.empty() ? L"" : L", ") + g.Type;
			return text;
		}
		case Column::Controllers: return g.Controllers;
	}
	return L"";
}
