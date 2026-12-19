#pragma once

#include "WslTreePage.h"

//
// The PID Namespaces page of a distribution's sheet: its PID namespaces (WinSys WslDistros::GetPidNamespaces) in a tree
// from the distribution's own (CWslTreePage), with each one's own processes under it: their PIDs in the distribution and
// in the namespace, and at every level between. A namespace shows its PID 1's PID, name and command line. A parent that
// could only be guessed says so in the Parent column.
//
class CWslPidNamespacesPage : public CWslTreePage<CWslPidNamespacesPage, WinSys::WslPidNamespace> {
public:
	explicit CWslPidNamespacesPage(WslDistroProperties const& props);

	// CWslTreePage
	static constexpr UINT NodeIcon = IDI_PROCESSES;
	static constexpr PCWSTR SubjectText = L"PID namespaces", CopyKeyText = L"Copy Namespace &ID";
	static std::span<WslTreeColumn const> Columns();
	static bool Query(std::wstring const& distro, std::vector<WinSys::WslPidNamespace>& nodes, std::wstring& error);
	static std::wstring KeyOf(WinSys::WslPidNamespace const& n) {
		return std::to_wstring(n.Id);
	}
	static uint32_t PidOf(WinSys::WslNamespaceProcess const& p) {
		return p.Pids[0];
	}
	static bool IsMuted(WinSys::WslPidNamespace const&) {
		return false;
	}
	std::wstring GetNodeText(WinSys::WslPidNamespace const& n, int column) const;
	std::wstring GetProcessText(WinSys::WslNamespaceProcess const& p, int column) const;
	int CompareNodes(WinSys::WslPidNamespace const& x, WinSys::WslPidNamespace const& y, int column) const;
	int CompareProcesses(WinSys::WslNamespaceProcess const& x, WinSys::WslNamespaceProcess const& y, int column) const;
	std::wstring StatusText() const;

private:
	enum class Column { Name, Pid, InnerPid, Pids, Processes, Level, Parent, CommandLine, _Count };
};
