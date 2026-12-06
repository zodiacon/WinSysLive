#include "pch.h"
#include "resource.h"
#include "WslNetworkPage.h"
#include "AppSettings.h"

using namespace WinSys;

namespace {
	// in CWslNetworkPage::Column order; the keys are stored in the WslNetworkColumns setting
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Protocol", L"Protocol", 70, LVCFMT_LEFT, true, true },
		{ L"State", L"State", 95, LVCFMT_LEFT, true },
		{ L"Local Address", L"LocalAddress", 240, LVCFMT_LEFT, true },
		{ L"Local Port", L"LocalPort", 70, LVCFMT_RIGHT, true },
		{ L"Remote Address", L"RemoteAddress", 140, LVCFMT_LEFT, true },
		{ L"Remote Port", L"RemotePort", 80, LVCFMT_RIGHT, true },
		{ L"Type", L"Type", 80, LVCFMT_LEFT, true },
		{ L"Send Queue", L"SendQueue", 80, LVCFMT_RIGHT, false },
		{ L"Receive Queue", L"ReceiveQueue", 90, LVCFMT_RIGHT, false },
		{ L"Inode", L"Inode", 80, LVCFMT_RIGHT, true },
		{ L"UID", L"Uid", 60, LVCFMT_RIGHT, false },
	};

	bool IsIp(WslSocket const& s) {
		return s.Kind == WslSocketKind::Tcp || s.Kind == WslSocketKind::Udp;
	}
}

std::span<ColumnLayout::ColumnDef const> CWslNetworkPage::Columns() {
	static_assert(_countof(s_Columns) == (int)Column::_Count);
	return s_Columns;
}

std::wstring CWslNetworkPage::LoadLayout() {
	return AppSettings::Get().WslNetworkColumns();
}

void CWslNetworkPage::StoreLayout(std::wstring const& layout) {
	auto& settings = AppSettings::Get();
	settings.WslNetworkColumns(layout);
	settings.Save();
}

void CWslNetworkPage::Update(WslDetails const& details) {
	if (details.NetworkAccess != WslAccess::Ok) {
		Clear(details.NetworkAccess == WslAccess::Gone ? WslPageStatus::Gone : WslPageStatus::Denied);
		return;
	}
	std::vector<WslSocketRow> rows;
	rows.reserve(details.Sockets.size());
	for (size_t i = 0; i < details.Sockets.size(); i++) {
		WslSocketRow row;
		row.Socket = details.Sockets[i];
		row.Index = i;
		rows.push_back(std::move(row));
	}
	Apply(rows);
}

std::wstring CWslNetworkPage::GetText(WslSocketRow const& row, int column) const {
	auto& s = row.Socket;
	switch ((Column)column) {
		case Column::Protocol: return WslProtocol::SocketKindName(s);
		case Column::State: return WslProtocol::SocketStateName(s);
		case Column::LocalAddress: return s.Kind == WslSocketKind::Unix && s.LocalAddress.empty() ? L"(unnamed)" : s.LocalAddress;
		case Column::LocalPort: return IsIp(s) || s.Kind == WslSocketKind::Netlink ? std::to_wstring(s.LocalPort) : L"";
		// a listening or unconnected socket's remote end is all zeros
		case Column::RemoteAddress: return IsIp(s) && s.RemotePort ? s.RemoteAddress : L"";
		case Column::RemotePort: return IsIp(s) && s.RemotePort ? std::to_wstring(s.RemotePort) : L"";
		case Column::Type: return s.Kind == WslSocketKind::Unix ? WslProtocol::UnixTypeName(s.UnixType) : L"";
		case Column::SendQueue: return s.Kind != WslSocketKind::Other ? std::to_wstring(s.SendQueue) : L"";
		case Column::ReceiveQueue: return s.Kind != WslSocketKind::Other ? std::to_wstring(s.ReceiveQueue) : L"";
		case Column::Inode: return std::to_wstring(s.Inode);
		case Column::Uid: return IsIp(s) && s.Uid != UINT32_MAX ? std::to_wstring(s.Uid) : L"";
	}
	return L"";
}

int CWslNetworkPage::Compare(WslSocketRow const& r1, WslSocketRow const& r2, int column) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	auto& a = r1.Socket;
	auto& b = r2.Socket;
	switch ((Column)column) {
		case Column::LocalPort: return compare(a.LocalPort, b.LocalPort);
		case Column::RemotePort: return compare(a.RemotePort, b.RemotePort);
		case Column::SendQueue: return compare(a.SendQueue, b.SendQueue);
		case Column::ReceiveQueue: return compare(a.ReceiveQueue, b.ReceiveQueue);
		case Column::Inode: return compare(a.Inode, b.Inode);
		case Column::Uid: return compare(a.Uid, b.Uid);
	}
	return 0;
}

PCWSTR CWslNetworkPage::StatusText(WslPageStatus status) const {
	switch (status) {
		case WslPageStatus::NoProcess: return L"Select a Linux process.";
		case WslPageStatus::Waiting: return L"Reading the process's sockets...";
		case WslPageStatus::Denied: return L"Not allowed to read the process's descriptors.";
		case WslPageStatus::Gone: return L"The process exited.";
		case WslPageStatus::Shown: return L"No sockets.";
	}
	return nullptr;
}
