#pragma once

#include <WinSys/Wsl.h>
#include "WslListPage.h"

struct WslSocketRow : WslPageRow {
	WinSys::WslSocket Socket;
	size_t Index{ 0 };	// its place among the process's descriptors' sockets
};

//
// The Network page of a Linux process's property sheet: its sockets, from the helper's details (WinSys
// WslDetails::Sockets: its descriptors' socket inodes found in its network namespace's tcp, tcp6, udp, udp6, unix and
// netlink tables), in its descriptors' order until sorted: protocol, state, local and remote address and port (a Unix
// socket's path as its local address, a netlink socket's protocol and port ID), a Unix socket's type, the queues,
// the inode and the owner's UID. A socket in none of those tables (packet, raw, vsock) shows only its inode. The columns
// are kept in the WslNetworkColumns setting.
//
class CWslNetworkPage : public CWslListPage<CWslNetworkPage, WslSocketRow> {
public:
	DECLARE_WND_CLASS_EX(L"WinSysLive_WslNetworkPage", 0, COLOR_WINDOW)

	void Update(WinSys::WslDetails const& details);

	// CWslListPage
	static std::span<ColumnLayout::ColumnDef const> Columns();
	static std::wstring LoadLayout();
	static void StoreLayout(std::wstring const& layout);
	std::wstring GetText(WslSocketRow const& row, int column) const;
	int Compare(WslSocketRow const& r1, WslSocketRow const& r2, int column) const;
	bool Before(WslSocketRow const& r1, WslSocketRow const& r2) const {
		return r1.Index < r2.Index;
	}
	std::wstring KeyOf(WslSocketRow const& row) const {
		return std::to_wstring(row.Socket.Inode);
	}
	PCWSTR StatusText(WslPageStatus status) const;

	BEGIN_MSG_MAP(CWslNetworkPage)
		CHAIN_MSG_MAP(CWslListPage)
	END_MSG_MAP()

private:
	enum class Column {
		Protocol, State, LocalAddress, LocalPort, RemoteAddress, RemotePort, Type, SendQueue, ReceiveQueue, Inode, Uid,
		_Count
	};
};
