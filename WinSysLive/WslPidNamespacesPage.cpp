#include "pch.h"
#include "WslPidNamespacesPage.h"

using namespace WinSys;

CWslPidNamespacesPage::CWslPidNamespacesPage(WslDistroProperties const& props) : CWslTreePage(props, L"PID Namespaces") {
}

std::span<WslTreeColumn const> CWslPidNamespacesPage::Columns() {
	static const WslTreeColumn columns[] = {
		{ L"Namespace / Process", 260, LVCFMT_LEFT }, { L"PID", 70, LVCFMT_RIGHT }, { L"PID Inside", 75, LVCFMT_RIGHT },
		{ L"PID at Each Level", 120, LVCFMT_LEFT }, { L"Processes", 70, LVCFMT_RIGHT }, { L"Level", 50, LVCFMT_RIGHT },
		{ L"Parent", 90, LVCFMT_LEFT }, { L"Command Line", 300, LVCFMT_LEFT },
	};
	static_assert(_countof(columns) == (int)Column::_Count);
	return columns;
}

bool CWslPidNamespacesPage::Query(std::wstring const& distro, std::vector<WslPidNamespace>& nodes, std::wstring& error) {
	return WslDistros::GetPidNamespaces(distro, nodes, error);
}

std::wstring CWslPidNamespacesPage::StatusText() const {
	uint32_t total = m_Nodes.empty() ? 0 : m_Nodes[0].TotalProcesses, nested = m_Nodes.empty() ? 0 : total - (uint32_t)m_Nodes[0].Processes.size();
	if (m_Nodes.size() == 1)
		return std::format(L"Only the distribution's own namespace, {} processes", total);
	return std::format(L"{} namespaces, {} processes ({} in nested namespaces)", m_Nodes.size(), total, nested);
}

std::wstring CWslPidNamespacesPage::GetProcessText(WslNamespaceProcess const& p, int column) const {
	switch ((Column)column) {
		case Column::Name: return p.Name;
		case Column::Pid: return std::to_wstring(p.Pids[0]);
		case Column::InnerPid: return std::to_wstring(p.Pids.back());
		case Column::Pids:
		{
			// the same as PID alone in the distribution's own
			std::wstring text;
			for (size_t i = 0; p.Pids.size() > 1 && i < p.Pids.size(); i++)
				text += (i ? L" / " : L"") + std::to_wstring(p.Pids[i]);
			return text;
		}
		case Column::CommandLine: return p.CommandLine;
	}
	return L"";
}

std::wstring CWslPidNamespacesPage::GetNodeText(WslPidNamespace const& n, int column) const {
	auto init = n.GetInit();
	switch ((Column)column) {
		case Column::Name: return std::to_wstring(n.Id) + (init ? L" (" + init->Name + L")" : L"");
		case Column::Processes: return std::to_wstring(n.TotalProcesses);
		case Column::Level: return std::to_wstring(n.Level);
		case Column::Parent: return n.Parent < 0 ? L"" : std::to_wstring(m_Nodes[n.Parent].Id) + (n.ParentGuessed ? L" (likely)" : L"");
	}
	return init ? GetProcessText(*init, column) : L"";
}

int CWslPidNamespacesPage::CompareProcesses(WslNamespaceProcess const& x, WslNamespaceProcess const& y, int column) const {
	switch ((Column)column) {
		case Column::Name: return ::_wcsicmp(x.Name.c_str(), y.Name.c_str());
		case Column::InnerPid: return Compare(x.Pids.back(), y.Pids.back());
		case Column::CommandLine: return ::_wcsicmp(x.CommandLine.c_str(), y.CommandLine.c_str());
	}
	return 0;
}

int CWslPidNamespacesPage::CompareNodes(WslPidNamespace const& x, WslPidNamespace const& y, int column) const {
	switch ((Column)column) {
		case Column::Processes: return Compare(x.TotalProcesses, y.TotalProcesses);
		case Column::Pid: case Column::Pids: case Column::InnerPid:
		{
			auto i1 = x.GetInit(), i2 = y.GetInit();
			return Compare(i1 ? i1->Pids[0] : 0, i2 ? i2->Pids[0] : 0);
		}
		case Column::CommandLine: return ::_wcsicmp(GetNodeText(x, column).c_str(), GetNodeText(y, column).c_str());
	}
	return 0;
}
