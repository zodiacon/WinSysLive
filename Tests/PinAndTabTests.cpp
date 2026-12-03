#include "pch.h"
#include "TestFramework.h"
#include "..\WinSysLive\PinnedProcesses.h"
#include "..\WinSysLive\ClosedTabs.h"

//
// Process > Pin to Top's names (WinSysLive\PinnedProcesses.h: the setting's text, case, toggling) and Details > Reopen
// Closed Tab's list (WinSysLive\ClosedTabs.h: the most recent first, a tab open again skipped, the limit)
//

TEST(Pinned_Text) {
	PinnedProcesses pins(L"Devenv.exe| notepad.exe ||DEVENV.EXE|");
	// trimmed, lowercase, no duplicates, no empty names
	CHECK_EQ(pins.GetCount(), size_t(2));
	CHECK_EQ(pins.ToText(), std::wstring(L"devenv.exe|notepad.exe"));
	CHECK(PinnedProcesses(L"").IsEmpty());
	CHECK(PinnedProcesses(L"  |  ").IsEmpty());
	// what it writes it reads back
	CHECK_EQ(PinnedProcesses(pins.ToText()).ToText(), pins.ToText());
}

TEST(Pinned_Contains) {
	PinnedProcesses pins(L"devenv.exe|System");
	CHECK(pins.Contains(L"DevEnv.EXE"));
	CHECK(pins.Contains(L"system"));
	// whole names only
	CHECK(!pins.Contains(L"devenv"));
	CHECK(!pins.Contains(L"devenv.exe2"));
	CHECK(!pins.Contains(L""));
}

TEST(Pinned_Toggle) {
	PinnedProcesses pins;
	CHECK(pins.Toggle(L"Code.exe"));
	CHECK(pins.Contains(L"code.exe"));
	CHECK(pins.Toggle(L"explorer.exe"));
	// unpinned by any case
	CHECK(!pins.Toggle(L"CODE.EXE"));
	CHECK(!pins.Contains(L"code.exe"));
	CHECK_EQ(pins.ToText(), std::wstring(L"explorer.exe"));
	// a process without a name can't be pinned
	CHECK(!pins.Toggle(L""));
	CHECK_EQ(pins.GetCount(), size_t(1));
}

namespace {
	enum class Tab { Processes, Threads, Services, Network, Disk };
}

TEST(ClosedTabs_Order) {
	ClosedTabs<Tab> closed;
	auto none = [](Tab) { return false; };
	ClosedTabs<Tab>::Entry entry{};
	CHECK(!closed.Pop(none, entry));
	CHECK(!closed.CanPop(none));

	closed.Push(Tab::Services, 2);
	closed.Push(Tab::Network, 4);
	closed.Push(Tab::Disk, 1);
	// closed again: back on top, with its new place
	closed.Push(Tab::Services, 3);
	CHECK_EQ(closed.GetCount(), size_t(3));
	CHECK(closed.Pop(none, entry));
	CHECK(entry.Tab == Tab::Services);
	CHECK_EQ(entry.Page, 3);
	CHECK(closed.Pop(none, entry));
	CHECK(entry.Tab == Tab::Disk);
	CHECK_EQ(entry.Page, 1);
	CHECK(closed.Pop(none, entry));
	CHECK(entry.Tab == Tab::Network);
	CHECK(!closed.Pop(none, entry));
}

TEST(ClosedTabs_SkipsOpen) {
	ClosedTabs<Tab> closed;
	closed.Push(Tab::Threads, 1);
	closed.Push(Tab::Network, 2);
	// Network was opened again from the Details menu: Threads is next, and Network is dropped
	auto open = [](Tab t) { return t == Tab::Network; };
	CHECK(closed.CanPop(open));
	ClosedTabs<Tab>::Entry entry{};
	CHECK(closed.Pop(open, entry));
	CHECK(entry.Tab == Tab::Threads);
	CHECK_EQ(closed.GetCount(), size_t(0));

	closed.Push(Tab::Network, 2);
	// Go Back opening it finds its place
	CHECK(closed.FindPage(Tab::Network) == std::optional<int>(2));
	CHECK(!closed.FindPage(Tab::Disk));
	CHECK(!closed.CanPop(open));
	CHECK(!closed.Pop(open, entry));
}

TEST(ClosedTabs_Limit) {
	ClosedTabs<int> closed;
	for (int i = 0; i < 30; i++)
		closed.Push(i, i);
	CHECK_EQ(closed.GetCount(), ClosedTabs<int>::Max);
	auto none = [](int) { return false; };
	ClosedTabs<int>::Entry entry{};
	int last = -1;
	while (closed.Pop(none, entry))
		last = entry.Tab;
	// the oldest kept is the 20th from the end
	CHECK_EQ(last, 30 - (int)ClosedTabs<int>::Max);
}
