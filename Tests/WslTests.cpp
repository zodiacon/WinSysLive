#include "pch.h"
#include "TestFramework.h"
#include "../WinSysLive/WslDistroHistory.h"
#include "../WinSysLive/WslStatusPage.h"
#include "../WinSysLive/WslChanges.h"
#include <WinSys/Wsl.h>
#include <unordered_set>

using namespace WinSys;

// WslProtocol's parsing on text in the helper's format, its lines as Ubuntu 26.04 under WSL 2.7 printed them (the
// helper's process chain sh <- Relay(<sh's pid>) <- SessionLeader <- init-systemd(Ub), names cut to 15 characters),
// and a live run of the helper in a running distribution (skipped when none runs)

namespace {
	const char Header[] =
		"#K 100 32 4096 7698\n"
		"#P\n"
		"root:x:0:0:root:/root:/bin/bash\n"
		"polkitd:x:987:987:User for polkitd:/:/usr/sbin/nologin\n"
		"zodia:x:1000:1000:,,,:/home/zodia:/bin/bash\n"
		"#R\n";

	const char Frame[] =
		"#F\n"
		"1234.56 38000.12\n"
		"cpu  1000 10 500 50000 200 0 30 0 0 0\n"
		"MemTotal:       32000000 kB\n"
		"MemAvailable:   20000000 kB\n"
		"#S\n"
		"1 (systemd) S 0 1 1 0 -1 4194560 42484 1720610 13 1006 73 88 40453 17745 20 0 1 0 158 25309184 3707 18446744073709551615 1 1 0 0 0 0 671173123 4096 1260 0 0 0 17 4 0 0 0 0 28396 0 0 0 0 0 0 0 0\n"
		"1816 (polkitd) S 1 1816 1816 0 -1 4194560 1138 0 2 0 146 41 0 0 20 0 4 0 1412900 313802752 2041 18446744073709551615 1 1 0 0 0 0 0 4096 16387 0 0 0 17 31 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"2 (init-systemd(Ub) S 1 2 0 0 -1 4194560 100 0 0 0 5 7 0 0 20 0 2 0 120 2957312 300 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"300 (tmux: server) S 2 300 300 0 -1 4194560 100 0 0 0 250 50 0 0 20 0 1 0 5000 9000000 1000 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"301 (a) b) Z 300 301 300 0 -1 4194560 0 0 0 0 0 0 0 0 20 0 1 0 6000 0 0 18446744073709551615 0 0 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"7692 (SessionLeader) S 2 7692 7692 0 -1 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900000 2957312 300 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"7693 (Relay(7698)) S 7692 7692 7692 0 -1 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900001 2957312 300 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"7698 (sh) S 7693 7698 7692 0 -1 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900002 2957312 300 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"7700 (cat) R 7698 7698 7692 0 -1 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900100 2957312 300 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
		"#U\n"
		"/proc/1/status:Uid:\t0\t0\t0\t0\n"
		"/proc/1816/status:Uid:\t987\t987\t987\t987\n"
		"/proc/300/status:Uid:\t1000\t1000\t1000\t1000\n"
		"/proc/301/status:Uid:\t4242\t4242\t4242\t4242\n"
		"#C\n"
		"==> /proc/1/cmdline <==\n"
		"/sbin/init \n"
		"==> /proc/1816/cmdline <==\n"
		"/usr/lib/polkit-1/polkitd --no-debug --log-level=notice \n"
		"==> /proc/300/cmdline <==\n"
		"tmux new -s work \n"
		"==> /proc/301/cmdline <==\n"
		"\n"
		"#E\n";
}

TEST(Wsl_ParseStat) {
	auto p = WslProtocol::ParseStat("1 (systemd) S 0 1 1 0 -1 4194560 42484 1720610 13 1006 73 88 40453 17745 20 0 1 0 158 25309184 3707 18446744073709551615 1 1", 4096);
	CHECK(p.has_value());
	if (p) {
		CHECK_EQ(p->Pid, 1u);
		CHECK_EQ(p->Name, std::wstring(L"systemd"));
		CHECK_EQ(p->State, L'S');
		CHECK_EQ(p->ParentPid, 0u);
		CHECK_EQ(p->UserTicks, uint64_t(73));
		CHECK_EQ(p->SystemTicks, uint64_t(88));
		CHECK_EQ(p->Threads, 1u);
		CHECK_EQ(p->StartTicks, uint64_t(158));
		CHECK_EQ(p->VirtualBytes, uint64_t(25309184));
		CHECK_EQ(p->ResidentBytes, uint64_t(3707) * 4096);
	}
	// a name with parentheses and spaces ends at the last ')'
	p = WslProtocol::ParseStat("7693 (Relay(7698)) S 7692 7692 7692 0 -1 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900001 2957312 300", 4096);
	CHECK(p && p->Name == L"Relay(7698)" && p->ParentPid == 7692);
	p = WslProtocol::ParseStat("301 (a) b) Z 300 301 300 0 -1 4194560 0 0 0 0 0 0 0 0 20 0 1 0 6000 0 0", 4096);
	CHECK(p && p->Name == L"a) b" && p->State == L'Z' && p->ParentPid == 300);
	// cut short, or not a stat line
	CHECK(!WslProtocol::ParseStat("1 (systemd) S 0 1", 4096).has_value());
	CHECK(!WslProtocol::ParseStat("==> /proc/1/cmdline <==", 4096).has_value());
}

TEST(Wsl_ParseHeader) {
	WslSystem system;
	CHECK(WslProtocol::ParseHeader(Header, system));
	CHECK_EQ(system.ClockTicks, 100u);
	CHECK_EQ(system.Processors, 32u);
	CHECK_EQ(system.PageSize, 4096u);
	CHECK_EQ(system.HelperPid, 7698u);
	CHECK_EQ(system.Users.size(), size_t(3));
	CHECK_EQ(system.Users[1000], std::wstring(L"zodia"));
	CHECK_EQ(system.Users[987], std::wstring(L"polkitd"));
	// without its end
	WslSystem partial;
	CHECK(!WslProtocol::ParseHeader("#K 100 32 4096 7698\n#P\nroot:x:0:0::/:/bin/sh\n", partial));
}

TEST(Wsl_ParseFrame) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	auto frame = WslProtocol::ParseFrame(Frame, system);
	CHECK(frame.has_value());
	if (!frame)
		return;
	CHECK(std::fabs(frame->UptimeSeconds - 1234.56) < 0.001);
	CHECK_EQ(frame->CpuTotalTicks, uint64_t(1000 + 10 + 500 + 50000 + 200 + 0 + 30 + 0));
	CHECK_EQ(frame->CpuIdleTicks, uint64_t(50000 + 200));
	CHECK_EQ(frame->MemTotal, uint64_t(32000000) * 1024);
	CHECK_EQ(frame->MemAvailable, uint64_t(20000000) * 1024);
	// the helper (7698), what it runs (7700) and its WSL session (7693, 7692) are left out
	std::vector<uint32_t> pids;
	for (auto& p : frame->Processes)
		pids.push_back(p.Pid);
	std::ranges::sort(pids);
	CHECK(pids == std::vector<uint32_t>({ 1, 2, 300, 301, 1816 }));
	auto find = [&](uint32_t pid) { return std::ranges::find(frame->Processes, pid, &WslProcess::Pid); };
	CHECK_EQ(find(1)->User, std::wstring(L"root"));
	CHECK_EQ(find(1)->CommandLine, std::wstring(L"/sbin/init"));
	CHECK_EQ(find(300)->User, std::wstring(L"zodia"));
	CHECK_EQ(find(300)->Name, std::wstring(L"tmux: server"));
	CHECK_EQ(find(300)->CommandLine, std::wstring(L"tmux new -s work"));
	CHECK_EQ(find(1816)->CommandLine, std::wstring(L"/usr/lib/polkit-1/polkitd --no-debug --log-level=notice"));
	// a user that isn't in /etc/passwd, and a zombie's empty command line
	CHECK_EQ(find(301)->User, std::wstring(L"4242"));
	CHECK(find(301)->CommandLine.empty());
	// cut short (no "#E"): not a frame
	std::string cut(Frame);
	cut.resize(cut.find("#C"));
	CHECK(!WslProtocol::ParseFrame(cut, system).has_value());
}

TEST(Wsl_ParseFrameThreads) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	// a frame asked for without threads has none
	auto frame = WslProtocol::ParseFrame(Frame, system);
	CHECK(frame && !frame->HasThreads && frame->Threads.empty());
	// with "#T" (head -n 1's headers and blank lines, as wsl-pro-service's printed them): the helper's (7698) left out
	std::string text(Frame);
	text.resize(text.find("#E"));
	text +=
		"#T\n"
		"==> /proc/1/task/1/stat <==\n"
		"1 (systemd) S 0 1 1 0 -1 4194560 59980 2374886 13 1007 104 122 41255 18173 20 0 1 0 158 25309184 3707 18446744073709551615 1 1 0 0\n"
		"\n"
		"==> /proc/1816/task/1816/stat <==\n"
		"1816 (polkitd) S 1 1816 1816 0 -1 4194560 1138 0 2 0 146 41 0 0 20 0 4 0 1412900 313802752 2041 18446744073709551615 1 1 0 0\n"
		"\n"
		"==> /proc/1816/task/1820/stat <==\n"
		"1820 (gdbus) S 1 1816 1816 0 -1 4194368 1 0 0 0 12 3 0 0 20 0 4 0 1412950 313802752 2041 18446744073709551615 1 1 0 0\n"
		"\n"
		"==> /proc/7698/task/7698/stat <==\n"
		"7698 (sh) S 7693 7698 7692 0 -1 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900002 2957312 300 18446744073709551615 1 1 0 0\n"
		"#E\n";
	frame = WslProtocol::ParseFrame(text, system);
	CHECK(frame && frame->HasThreads);
	if (!frame)
		return;
	CHECK_EQ(frame->Threads.size(), size_t(3));
	auto find = [&](uint32_t tid) { return std::ranges::find(frame->Threads, tid, &WslThread::Tid); };
	CHECK(find(7698) == frame->Threads.end());
	auto gdbus = find(1820);
	CHECK(gdbus != frame->Threads.end());
	if (gdbus != frame->Threads.end()) {
		CHECK_EQ(gdbus->Pid, 1816u);
		CHECK_EQ(gdbus->Name, std::wstring(L"gdbus"));
		CHECK_EQ(gdbus->State, L'S');
		CHECK_EQ(gdbus->UserTicks, uint64_t(12));
		CHECK_EQ(gdbus->SystemTicks, uint64_t(3));
		CHECK_EQ(gdbus->StartTicks, uint64_t(1412950));
	}
	CHECK(find(1816) != frame->Threads.end() && find(1816)->Pid == 1816);
}

TEST(Wsl_StateNamesAndStartTime) {
	CHECK_EQ(std::wstring(WslProtocol::StateName(L'S')), std::wstring(L"Sleeping"));
	CHECK_EQ(std::wstring(WslProtocol::StateName(L'Z')), std::wstring(L"Zombie"));
	CHECK_EQ(std::wstring(WslProtocol::StateName(L'D')), std::wstring(L"Disk sleep"));
	CHECK_EQ(std::wstring(WslProtocol::StateName(L'?')), std::wstring());
	// started 100 s after boot, read 1,000 s after boot: 900 s before the read
	WslProcess p;
	p.StartTicks = 100 * 100;
	int64_t read = 133'000'000'000'000'000LL;
	CHECK_EQ(p.StartTime(1000.0, read, 100), read - 900LL * 10'000'000);
}

// a process's details (WslDetails), as Ubuntu 26.04's systemd and a node process printed them as root

TEST(Wsl_ParseStatScheduling) {
	// priority 20, nice 0, last on processor 30, SCHED_OTHER (exit_signal -1 before the processor)
	auto t = WslProtocol::ParseStat("1952 (jemalloc_bg_thd) S 1865 1778 1778 34819 1778 4194368 8 3377 0 7 2 0 2 0 20 0 31 0 1592947 3043074048 42746 18446744073709551615 100290228454800 100290228837216 140723574842992 0 0 0 2147221247 4096 17474 1 0 0 -1 30 0 0 0 0 0 100290228857000", 4096);
	CHECK(t.has_value());
	if (t) {
		CHECK_EQ(t->Priority, 20);
		CHECK_EQ(t->Nice, 0);
		CHECK_EQ(t->Processor, 30u);
		CHECK_EQ(t->Policy, 0u);
	}
	// nice -20 (priority 0), and a real-time FIFO thread (priority -51, policy 1)
	t = WslProtocol::ParseStat("50 (kworker/u) S 2 0 0 0 -1 69238880 0 0 0 0 0 0 0 0 0 -20 1 0 40 0 0 18446744073709551615 0 0 0 0 0 0 0 2147483647 0 0 0 0 17 3 0 0 0 0 0", 4096);
	CHECK(t && t->Priority == 0 && t->Nice == -20 && t->Processor == 3 && t->Policy == 0);
	t = WslProtocol::ParseStat("60 (irq/9-acpi) S 2 0 0 0 -1 2129984 0 0 0 0 0 0 0 0 -51 0 1 0 41 0 0 18446744073709551615 0 0 0 0 0 0 0 2147483647 0 0 0 0 17 5 50 1 0", 4096);
	CHECK(t && t->Priority == -51 && t->Processor == 5 && t->Policy == 1);
	CHECK_EQ(WslProtocol::PolicyName(1), std::wstring(L"FIFO"));
	CHECK_EQ(WslProtocol::PolicyName(0), std::wstring(L"Normal"));
	CHECK_EQ(WslProtocol::PolicyName(9), std::wstring(L"9"));
}

TEST(Wsl_ParseMapping) {
	auto m = WslProtocol::ParseMapping("5ab5d6420000-5ab5d6430000 r-xp 00008000 08:30 302725                     /usr/lib/systemd/systemd");
	CHECK(m.has_value());
	if (m) {
		CHECK_EQ(m->Start, uint64_t(0x5ab5d6420000));
		CHECK_EQ(m->End, uint64_t(0x5ab5d6430000));
		CHECK_EQ(m->Protection, std::wstring(L"r-xp"));
		CHECK_EQ(m->Offset, uint64_t(0x8000));
		CHECK_EQ(m->Device, std::wstring(L"08:30"));
		CHECK_EQ(m->Inode, uint64_t(302725));
		CHECK_EQ(m->Path, std::wstring(L"/usr/lib/systemd/systemd"));
		CHECK(!m->Deleted);
	}
	m = WslProtocol::ParseMapping("5ab5fed93000-5ab5ff06c000 rw-p 00000000 00:00 0                          [heap]");
	CHECK(m && m->Inode == 0 && m->Path == L"[heap]");
	// anonymous: nothing after the inode but a space
	m = WslProtocol::ParseMapping("73d9b5818000-73d9b581b000 rw-p 00000000 00:00 0 ");
	CHECK(m && m->Path.empty() && m->End - m->Start == 0x3000);
	// a path with spaces, and a deleted file
	m = WslProtocol::ParseMapping("7f0000000000-7f0000001000 r--s 00000000 08:30 77 /home/u/my file.dat");
	CHECK(m && m->Path == L"/home/u/my file.dat" && m->Protection == L"r--s");
	m = WslProtocol::ParseMapping("7f0000001000-7f0000002000 r-xp 00001000 08:30 78 /tmp/old lib.so (deleted)");
	CHECK(m && m->Path == L"/tmp/old lib.so" && m->Deleted);
	// not mappings
	CHECK(!WslProtocol::ParseMapping("").has_value());
	CHECK(!WslProtocol::ParseMapping("#A").has_value());
	CHECK(!WslProtocol::ParseMapping("==> /proc/1/maps <==").has_value());
	CHECK(!WslProtocol::ParseMapping("7f00-7e00 r-xp 0 08:30 1 /x").has_value());
}

TEST(Wsl_ParseFileLine) {
	// GNU's, with an ACL's '+'
	auto d = WslProtocol::ParseFileLine("lrwx------+ 1 root root 64 Dec  5 17:17 100 -> socket:[10449]");
	CHECK(d.has_value());
	if (d) {
		CHECK_EQ(d->Fd, 100u);
		CHECK(d->Type == WslFileType::Socket);
		CHECK_EQ(d->Inode, uint64_t(10449));
		CHECK_EQ(d->Target, std::wstring(L"socket:[10449]"));
	}
	// busybox's columns
	d = WslProtocol::ParseFileLine("lr-x------    1 root     root            64 Dec  5 17:17 4 -> pipe:[2231]");
	CHECK(d && d->Fd == 4 && d->Type == WslFileType::Pipe && d->Inode == 2231);
	d = WslProtocol::ParseFileLine("lrwx------  1 root root 64 Dec  5 17:17 0 -> /dev/null");
	CHECK(d && d->Fd == 0 && d->Type == WslFileType::Device);
	d = WslProtocol::ParseFileLine("lr-x------  1 root root 64 Dec  5 17:17 11 -> anon_inode:inotify");
	CHECK(d && d->Type == WslFileType::AnonInode && d->Inode == 0);
	// a path with spaces and an arrow of its own
	d = WslProtocol::ParseFileLine("l-wx------  1 pavel pavel 64 Dec  5 15:33 10 -> /home/pavel/a -> b.log");
	CHECK(d && d->Fd == 10 && d->Type == WslFileType::File && d->Target == L"/home/pavel/a -> b.log");
	d = WslProtocol::ParseFileLine("lrwx------  1 root root 64 Jan  1  2025 7 -> net:[4026531840]");
	CHECK(d && d->Type == WslFileType::Other);
	// not descriptors
	CHECK(!WslProtocol::ParseFileLine("total 0").has_value());
	CHECK(!WslProtocol::ParseFileLine("").has_value());
	CHECK(!WslProtocol::ParseFileLine("lrwxrwxrwx 1 root root 0 Dec  5 17:17 exe -> /usr/bin/x").has_value());
}

TEST(Wsl_FileFlagsAndRequestLine) {
	CHECK_EQ(WslProtocol::FileFlagsText(0100002), std::wstring(L"Read/Write"));
	CHECK_EQ(WslProtocol::FileFlagsText(02004002), std::wstring(L"Read/Write, Non-blocking, Close on exec"));
	CHECK_EQ(WslProtocol::FileFlagsText(02001), std::wstring(L"Write, Append"));
	CHECK_EQ(WslProtocol::FileFlagsText(0), std::wstring(L"Read"));
	CHECK_EQ(WslProtocol::FileFlagsText(012000000), std::wstring(L"Path, Close on exec"));
	CHECK_EQ(std::wstring(WslProtocol::FileTypeName(WslFileType::AnonInode)), std::wstring(L"Anonymous inode"));
	CHECK_EQ(WslProtocol::RequestLine(false), std::string("- - 0\n"));
	CHECK_EQ(WslProtocol::RequestLine(true), std::string("t - 0\n"));
	CHECK_EQ(WslProtocol::RequestLine(false, 1816, WslDetailKind::Maps | WslDetailKind::Threads), std::string("- mh 1816\n"));
	CHECK_EQ(WslProtocol::RequestLine(true, 300, WslDetailKind::Files), std::string("t f 300\n"));
	CHECK_EQ(WslProtocol::RequestLine(false, 7, WslDetailKind::Memory | WslDetailKind::Environment | WslDetailKind::Threads), std::string("- hes 7\n"));
	CHECK_EQ(WslProtocol::RequestLine(false, 9, WslDetailKind::Network | WslDetailKind::Files), std::string("- fn 9\n"));
	// no process, or nothing asked: no details
	CHECK_EQ(WslProtocol::RequestLine(false, 0, WslDetailKind::Maps), std::string("- - 0\n"));
	CHECK_EQ(WslProtocol::RequestLine(false, 5, WslDetailKind::None), std::string("- - 0\n"));
	// the processes' smaps_rollup, with the threads or without
	CHECK_EQ(WslProtocol::RequestLine(false, 0, WslDetailKind::None, true), std::string("r - 0\n"));
	CHECK_EQ(WslProtocol::RequestLine(true, 12, WslDetailKind::Files, true), std::string("tr f 12\n"));
}

// smaps_rollup's lines as kali-linux's 6.18 kernel printed them for systemd: PSS, USS (private clean and dirty), dirty
// (private and shared) and the swapped pages' PSS; a process without them (a kernel thread's is empty) has none
TEST(Wsl_ParseFrameRollup) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	auto text = std::string(Frame);
	text.insert(text.find("#E\n"),
		"#Y\n"
		"/proc/1/smaps_rollup:Pss:                7011 kB\n"
		"/proc/1/smaps_rollup:Shared_Dirty:         12 kB\n"
		"/proc/1/smaps_rollup:Private_Clean:       304 kB\n"
		"/proc/1/smaps_rollup:Private_Dirty:      3944 kB\n"
		"/proc/1/smaps_rollup:SwapPss:              20 kB\n"
		"/proc/300/smaps_rollup:Pss:               100 kB\n");
	auto frame = WslProtocol::ParseFrame(text, system);
	CHECK(frame && frame->HasRollup);
	if (!frame)
		return;
	auto find = [&](uint32_t pid) { return std::ranges::find(frame->Processes, pid, &WslProcess::Pid); };
	auto init = find(1);
	CHECK(init->HasRollup);
	CHECK_EQ(init->Pss, 7011ull * 1024);
	CHECK_EQ(init->Uss, (304ull + 3944) * 1024);
	CHECK_EQ(init->Dirty, (3944ull + 12) * 1024);
	CHECK_EQ(init->SwapPss, 20ull * 1024);
	CHECK(find(300)->HasRollup && find(300)->Pss == 100 * 1024 && find(300)->Uss == 0);
	CHECK(!find(1816)->HasRollup && find(1816)->Pss == 0);
	// the command lines before them, as before
	CHECK_EQ(find(300)->CommandLine, std::wstring(L"tmux new -s work"));
	// a frame that didn't ask
	auto plain = WslProtocol::ParseFrame(Frame, system);
	CHECK(plain && !plain->HasRollup && std::ranges::none_of(plain->Processes, [](auto& p) { return p.HasRollup; }));
}

// WSL's Windows processes, with the command lines they had here (wsl.exe from Windows Terminal, VS Code and the
// WSL tab's Open Shell; wslhost.exe; the VM's)
TEST(Wsl_WindowsProcesses) {
	auto p = WslWindowsProcess::Parse(L"wsl.exe", LR"("C:\WINDOWS\system32\wsl.exe" --cd "~" --distribution-id {fa9a7c96-f6e1-4423-9c3a-59f5b9fa61af})");
	CHECK(p && p->DistroId == L"{fa9a7c96-f6e1-4423-9c3a-59f5b9fa61af}" && p->DistroName.empty() && !p->IsVm);
	p = WslWindowsProcess::Parse(L"WSL.EXE", LR"(C:\WINDOWS\System32\wsl.exe -d Ubuntu-26.04 sh -c '"$VSCODE_WSL_EXT_LOCATION/scripts/wslServer.sh" -d other')");
	CHECK(p && p->DistroName == L"Ubuntu-26.04" && p->DistroId.empty());
	p = WslWindowsProcess::Parse(L"wsl.exe", LR"(C:\WINDOWS\system32\wsl.exe -u root --distribution kali-linux --cd ~)");
	CHECK(p && p->DistroName == L"kali-linux");
	// the command's own -d isn't wsl.exe's
	p = WslWindowsProcess::Parse(L"wsl.exe", LR"(wsl.exe -e /bin/sh -c "x -d other")");
	CHECK(p && p->DistroName.empty() && p->DistroId.empty());
	p = WslWindowsProcess::Parse(L"wsl.exe", L"wsl.exe --shutdown");
	CHECK(p && p->DistroName.empty() && p->DistroId.empty());
	p = WslWindowsProcess::Parse(L"wslhost.exe", L" --distro-id {c2aeabee-6194-4907-82a5-555491884240} --vm-id {a36ac73e-0d0f-4660-807d-08bc5ee6e21a} --handle 868 --event 884 --parent 888");
	CHECK(p && p->DistroId == L"{c2aeabee-6194-4907-82a5-555491884240}");
	p = WslWindowsProcess::Parse(L"wslhost.exe", L" --vm-id {a36ac73e-0d0f-4660-807d-08bc5ee6e21a} --handle 2740");
	CHECK(p && p->DistroId.empty() && !p->IsVm);
	p = WslWindowsProcess::Parse(L"vmmemWSL", L"");
	CHECK(p && p->IsVm);
	CHECK(WslWindowsProcess::Parse(L"wslrelay.exe", L" --mode 1 --vm-id {a36ac73e-0d0f-4660-807d-08bc5ee6e21a} --handle 2648").has_value());
	CHECK(!WslWindowsProcess::Parse(L"vmmem", L"").has_value());
	CHECK(!WslWindowsProcess::Parse(L"notepad.exe", L"notepad.exe -d x").has_value());
	// found by ID (case aside) or by name
	std::vector<WslDistro> distros(2);
	distros[0].Name = L"Ubuntu-26.04";
	distros[0].Id = L"{FA9A7C96-F6E1-4423-9C3A-59F5B9FA61AF}";
	distros[1].Name = L"kali-linux";
	distros[1].Id = L"{c2aeabee-6194-4907-82a5-555491884240}";
	WslWindowsProcess byId{ L"", L"{fa9a7c96-f6e1-4423-9c3a-59f5b9fa61af}" }, byName{ L"KALI-linux" }, none{ L"Debian" };
	CHECK(byId.Find(distros) == &distros[0]);
	CHECK(byName.Find(distros) == &distros[1]);
	CHECK(none.Find(distros) == nullptr);
	CHECK(WslWindowsProcess{}.Find(distros) == nullptr);
}

namespace {
	// the frame's end replaced by the text (its "#E" with it)
	std::string WithFrameEnd(std::string const& tail) {
		std::string text(Frame);
		text.resize(text.find("#E"));
		return text + tail;
	}
}

TEST(Wsl_ParseFrameDetails) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	auto text = WithFrameEnd(
		"#M 1816\n"
		"5ab5d6418000-5ab5d6420000 r--p 00000000 08:30 302725                     /usr/lib/polkit-1/polkitd\n"
		"5ab5d6420000-5ab5d6430000 r-xp 00008000 08:30 302725                     /usr/lib/polkit-1/polkitd\n"
		"5ab5d643a000-5ab5d643b000 rw-p 00022000 08:30 302725                     /usr/lib/polkit-1/polkitd\n"
		"5ab5fed93000-5ab5ff06c000 rw-p 00000000 00:00 0                          [heap]\n"
		"73d9b5200000-73d9b52e4000 r--p 00000000 08:30 20079                      /usr/lib/x86_64-linux-gnu/libcrypto.so.3\n"
		"73d9b52e4000-73d9b5679000 r-xp 000e4000 08:30 20079                      /usr/lib/x86_64-linux-gnu/libcrypto.so.3\n"
		"73d9b5818000-73d9b581b000 rw-p 00000000 00:00 0 \n"
		"7300000a0000-7300000b0000 r--p 00000000 08:30 555                        /usr/share/locale/C.utf8/LC_CTYPE\n"
		"#D 1816\n"
		"total 0\n"
		"lrwx------  1 root root 64 Dec  5 17:17 0 -> /dev/null\n"
		"lrwx------  1 root root 64 Dec  5 17:17 10 -> anon_inode:[eventfd]\n"
		"lrwx------+ 1 root root 64 Dec  5 17:17 3 -> socket:[10449]\n"
		"#I\n"
		"==> /dev/null <==\n"
		"\n"
		"==> /proc/1816/fdinfo/0 <==\n"
		"pos:\t0\n"
		"flags:\t0100002\n"
		"\n"
		"==> /proc/1816/fdinfo/10 <==\n"
		"pos:\t0\n"
		"flags:\t02004002\n"
		"\n"
		"==> /proc/1816/fdinfo/3 <==\n"
		"pos:\t12\n"
		"flags:\t02000002\n"
		"\n"
		"#H 1816\n"
		"==> /dev/null <==\n"
		"\n"
		"==> /proc/1816/task/1816/stat <==\n"
		"1816 (polkitd) S 1 1816 1816 0 -1 4194560 1138 0 2 0 146 41 0 0 20 0 4 0 1412900 313802752 2041 18446744073709551615 1 1 0 0 0 0 0 4096 16387 0 0 0 17 31 0 0 0 0 0\n"
		"\n"
		"==> /proc/1816/task/1820/stat <==\n"
		"1820 (gdbus) S 1 1816 1816 0 -1 4194368 1 0 0 0 12 3 0 0 20 0 4 0 1412950 313802752 2041 18446744073709551615 1 1 0 0 0 0 0 4096 16387 0 0 0 -1 7 0 0 0 0 0\n"
		"\n"
		"==> /proc/1816/task/1816/wchan <==\n"
		"do_epoll_wait\n"
		"==> /proc/1816/task/1820/wchan <==\n"
		"0\n"
		"#E\n");
	auto frame = WslProtocol::ParseFrame(text, system);
	CHECK(frame && frame->Details.has_value());
	if (!frame || !frame->Details)
		return;
	// the frame itself as without details
	CHECK_EQ(frame->Processes.size(), size_t(5));
	auto& d = *frame->Details;
	CHECK_EQ(d.Pid, 1816u);
	CHECK(d.Kinds == (WslDetailKind::Maps | WslDetailKind::Files | WslDetailKind::Threads));
	CHECK(d.MapsAccess == WslAccess::Ok && d.FilesAccess == WslAccess::Ok && d.ThreadsAccess == WslAccess::Ok);
	CHECK_EQ(d.Mappings.size(), size_t(8));
	// the files mapped, by base: polkitd's three mappings one module, code in it; libcrypto's two; the locale file data
	auto modules = d.GetModules();
	CHECK_EQ(modules.size(), size_t(3));
	if (modules.size() == 3) {
		CHECK_EQ(modules[0].Path, std::wstring(L"/usr/lib/polkit-1/polkitd"));
		CHECK_EQ(modules[0].Base, uint64_t(0x5ab5d6418000));
		CHECK_EQ(modules[0].End, uint64_t(0x5ab5d643b000));
		CHECK_EQ(modules[0].MappedBytes, uint64_t(0x8000 + 0x10000 + 0x1000));
		CHECK_EQ(modules[0].Mappings, 3u);
		CHECK(modules[0].Executable);
		CHECK_EQ(modules[1].Path, std::wstring(L"/usr/share/locale/C.utf8/LC_CTYPE"));
		CHECK(!modules[1].Executable);
		CHECK_EQ(modules[2].Path, std::wstring(L"/usr/lib/x86_64-linux-gnu/libcrypto.so.3"));
		CHECK_EQ(modules[2].Mappings, 2u);
	}
	// the descriptors by number, with their fdinfo
	CHECK_EQ(d.Files.size(), size_t(3));
	if (d.Files.size() == 3) {
		CHECK(d.Files[0].Fd == 0 && d.Files[1].Fd == 3 && d.Files[2].Fd == 10);
		CHECK(d.Files[0].HasInfo && d.Files[0].Flags == 0100002);
		CHECK(d.Files[1].HasInfo && d.Files[1].Position == 12 && d.Files[1].Type == WslFileType::Socket);
		CHECK_EQ(WslProtocol::FileFlagsText(d.Files[2].Flags), std::wstring(L"Read/Write, Non-blocking, Close on exec"));
	}
	// the threads by TID, with their scheduling and wait channels ("0": none)
	CHECK_EQ(d.Threads.size(), size_t(2));
	if (d.Threads.size() == 2) {
		CHECK(d.Threads[0].Tid == 1816 && d.Threads[0].Pid == 1816 && d.Threads[0].Name == L"polkitd");
		CHECK_EQ(d.Threads[0].WaitChannel, std::wstring(L"do_epoll_wait"));
		CHECK_EQ(d.Threads[0].Processor, 31u);
		CHECK(d.Threads[1].Tid == 1820 && d.Threads[1].Pid == 1816 && d.Threads[1].Name == L"gdbus");
		CHECK(d.Threads[1].WaitChannel.empty());
		CHECK_EQ(d.Threads[1].Processor, 7u);
		CHECK_EQ(d.Threads[1].UserTicks, uint64_t(12));
	}
	// a frame without details has none
	CHECK(!WslProtocol::ParseFrame(Frame, system)->Details.has_value());
}

TEST(Wsl_ParseFrameDetailsAccess) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	// another user's process, the helper not root: maps and descriptors not allowed (fdinfo's glob then unmatched)
	auto frame = WslProtocol::ParseFrame(WithFrameEnd(
		"#M 1\n#A\n"
		"#D 1\n#A\n#I\n==> /dev/null <==\n\n"
		"#E\n"), system);
	CHECK(frame && frame->Details);
	if (frame && frame->Details) {
		auto& d = *frame->Details;
		CHECK_EQ(d.Pid, 1u);
		CHECK(d.Kinds == (WslDetailKind::Maps | WslDetailKind::Files));
		CHECK(d.MapsAccess == WslAccess::Denied && d.FilesAccess == WslAccess::Denied && d.ThreadsAccess == WslAccess::Ok);
		CHECK(d.Mappings.empty() && d.Files.empty());
	}
	// a process that exited
	frame = WslProtocol::ParseFrame(WithFrameEnd(
		"#M 4242\n#G\n"
		"#D 4242\n#G\n#I\n==> /dev/null <==\n\n"
		"#H 4242\n#G\n"
		"#E\n"), system);
	CHECK(frame && frame->Details);
	if (frame && frame->Details) {
		auto& d = *frame->Details;
		CHECK(d.MapsAccess == WslAccess::Gone && d.FilesAccess == WslAccess::Gone && d.ThreadsAccess == WslAccess::Gone);
	}
	// threads asked for, none read (it exited between the test and the reads): gone
	frame = WslProtocol::ParseFrame(WithFrameEnd("#H 4242\n==> /dev/null <==\n\n\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->ThreadsAccess == WslAccess::Gone);
	// details cut short: not a frame
	CHECK(!WslProtocol::ParseFrame(WithFrameEnd("#M 1\n5ab5d6418000-5ab5d6420000 r--p 00000000 08:30 1 /x\n"), system).has_value());
}

TEST(Wsl_ParseRegionLine) {
	WslRegion r;
	CHECK(WslProtocol::ParseRegionLine("Rss:                  36 kB", r));
	CHECK(WslProtocol::ParseRegionLine("Pss:                  11 kB", r));
	CHECK(WslProtocol::ParseRegionLine("Shared_Clean:         36 kB", r));
	CHECK(WslProtocol::ParseRegionLine("Private_Dirty:         8 kB", r));
	CHECK(WslProtocol::ParseRegionLine("Swap:                  4 kB", r));
	CHECK(WslProtocol::ParseRegionLine("VmFlags: rd ex mr mw me sd ", r));
	// known lines that aren't kept
	CHECK(WslProtocol::ParseRegionLine("KernelPageSize:        4 kB", r));
	CHECK(WslProtocol::ParseRegionLine("Pss_Dirty:             0 kB", r));
	CHECK_EQ(r.Rss, 36ull * 1024);
	CHECK_EQ(r.Pss, 11ull * 1024);
	CHECK_EQ(r.Shared(), 36ull * 1024);
	CHECK_EQ(r.Private(), 8ull * 1024);
	CHECK_EQ(r.Swap, 4ull * 1024);
	CHECK_EQ(r.Flags, std::wstring(L"rd ex mr mw me sd"));
	// not a region's line: no colon, no kB
	CHECK(!WslProtocol::ParseRegionLine("5646f6c6c000-5646f6c75000 r--p 00000000 08:40 22209 /x", r));
	CHECK(!WslProtocol::ParseRegionLine("THPeligible:           0", r));
}

TEST(Wsl_ParseFrameEnvironmentAndMemory) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	auto frame = WslProtocol::ParseFrame(WithFrameEnd(
		"#V 1816\n"
		"=container=wsl\n"
		"=PATH=/usr/bin:/bin\n"
		"=MULTI=first\n"
		"=second line\n"
		"=EMPTY=\n"
		"=EQUALS=a=b\n"
		"#Q 1816\n"
		"5646f6c6c000-5646f6c75000 r--p 00000000 08:40 22209                      /usr/lib/systemd/systemd\n"
		"Size:                 36 kB\n"
		"Rss:                  36 kB\n"
		"Pss:                  11 kB\n"
		"Shared_Clean:         36 kB\n"
		"Private_Dirty:         0 kB\n"
		"THPeligible:           0\n"
		"VmFlags: rd mr mw me sd \n"
		"5ab5fed93000-5ab5ff06c000 rw-p 00000000 00:00 0                          [heap]\n"
		"Size:               2916 kB\n"
		"Rss:                 400 kB\n"
		"Private_Dirty:       400 kB\n"
		"Anonymous:           400 kB\n"
		"Swap:                 12 kB\n"
		"VmFlags: rd wr mr mw me ac sd \n"
		"#E\n"), system);
	CHECK(frame && frame->Details);
	if (!frame || !frame->Details)
		return;
	auto& d = *frame->Details;
	CHECK_EQ(d.Pid, 1816u);
	CHECK(d.Kinds == (WslDetailKind::Environment | WslDetailKind::Memory));
	CHECK(d.EnvironmentAccess == WslAccess::Ok && d.MemoryAccess == WslAccess::Ok);
	// in the process's order; a value's line break kept; a value with '=' whole
	CHECK_EQ(d.Environment.size(), size_t(5));
	if (d.Environment.size() == 5) {
		CHECK_EQ(d.Environment[0].first, std::wstring(L"container"));
		CHECK_EQ(d.Environment[0].second, std::wstring(L"wsl"));
		CHECK_EQ(d.Environment[2].first, std::wstring(L"MULTI"));
		CHECK_EQ(d.Environment[2].second, std::wstring(L"first\nsecond line"));
		CHECK_EQ(d.Environment[3].second, std::wstring());
		CHECK_EQ(d.Environment[4].second, std::wstring(L"a=b"));
	}
	CHECK_EQ(d.Regions.size(), size_t(2));
	if (d.Regions.size() == 2) {
		auto& code = d.Regions[0];
		CHECK_EQ(code.Mapping.Path, std::wstring(L"/usr/lib/systemd/systemd"));
		CHECK_EQ(code.Rss, 36ull * 1024);
		CHECK_EQ(code.Pss, 11ull * 1024);
		CHECK_EQ(code.Shared(), 36ull * 1024);
		CHECK_EQ(code.Flags, std::wstring(L"rd mr mw me sd"));
		auto& heap = d.Regions[1];
		CHECK_EQ(heap.Mapping.Path, std::wstring(L"[heap]"));
		CHECK_EQ(heap.Mapping.End - heap.Mapping.Start, 2916ull * 1024);
		CHECK_EQ(heap.Private(), 400ull * 1024);
		CHECK_EQ(heap.Anonymous, 400ull * 1024);
		CHECK_EQ(heap.Swap, 12ull * 1024);
	}
	// not allowed (the helper not root: "=#A" from the environment's sed), and gone
	frame = WslProtocol::ParseFrame(WithFrameEnd("#V 1\n=#A\n#Q 1\n#A\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->EnvironmentAccess == WslAccess::Denied && frame->Details->MemoryAccess == WslAccess::Denied);
	CHECK(frame && frame->Details && frame->Details->Environment.empty() && frame->Details->Regions.empty());
	frame = WslProtocol::ParseFrame(WithFrameEnd("#V 4242\n#G\n#Q 4242\n#G\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->EnvironmentAccess == WslAccess::Gone && frame->Details->MemoryAccess == WslAccess::Gone);
}

TEST(Wsl_ParseFrameStatusAndLimits) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	// as Ubuntu's systemd (PID 1) had them, cut short
	auto frame = WslProtocol::ParseFrame(WithFrameEnd(
		"#J 1\n"
		"=Name:\tsystemd\n"
		"=Umask:\t0000\n"
		"=State:\tS (sleeping)\n"
		"=Uid:\t0\t0\t0\t0\n"
		"=Groups:\t\n"
		"=SigBlk:\t7fefc1fe28014a03\n"
		"=CapEff:\t000001ffffffffff\n"
		"=NoNewPrivs:\t0\n"
		"=Seccomp:\t0\n"
		"=Cpus_allowed_list:\t0-15\n"
		"=voluntary_ctxt_switches:\t1946\n"
		"~Limit                     Soft Limit           Hard Limit           Units     \n"
		"~Max cpu time              unlimited            unlimited            seconds   \n"
		"~Max open files            1024                 524288               files     \n"
		"~Max nice priority         0                    0                    \n"
		"~Max realtime timeout      unlimited            unlimited            us        \n"
		"#E\n"), system);
	CHECK(frame && frame->Details);
	if (!frame || !frame->Details)
		return;
	auto& d = *frame->Details;
	CHECK_EQ(d.Pid, 1u);
	CHECK(d.Kinds == WslDetailKind::Status && d.StatusAccess == WslAccess::Ok);
	CHECK_EQ(d.Status.size(), size_t(11));
	CHECK_EQ(d.GetStatus(L"Name"), std::wstring(L"systemd"));
	CHECK_EQ(d.GetStatus(L"State"), std::wstring(L"S (sleeping)"));
	// the tabs between values kept, the leading one gone; an empty value
	CHECK_EQ(d.GetStatus(L"Uid"), std::wstring(L"0\t0\t0\t0"));
	CHECK_EQ(d.GetStatus(L"Groups"), std::wstring());
	CHECK_EQ(d.GetStatus(L"Missing"), std::wstring());
	CHECK_EQ(d.Limits.size(), size_t(4));
	if (d.Limits.size() == 4) {
		CHECK_EQ(d.Limits[0].Name, std::wstring(L"Max cpu time"));
		CHECK_EQ(d.Limits[0].Soft, std::wstring(L"unlimited"));
		CHECK_EQ(d.Limits[0].Units, std::wstring(L"seconds"));
		CHECK_EQ(d.Limits[1].Soft, std::wstring(L"1024"));
		CHECK_EQ(d.Limits[1].Hard, std::wstring(L"524288"));
		CHECK_EQ(d.Limits[1].Units, std::wstring(L"files"));
		// no units
		CHECK_EQ(d.Limits[2].Hard, std::wstring(L"0"));
		CHECK_EQ(d.Limits[2].Units, std::wstring());
		CHECK_EQ(d.Limits[3].Units, std::wstring(L"us"));
	}
	// the masks: all 41 capabilities, and the blocked signals
	auto caps = WslProtocol::ParseMask(d.GetStatus(L"CapEff"));
	CHECK(caps && *caps == 0x1ffffffffffull);
	auto names = WslProtocol::CapabilityNames(caps.value_or(0));
	CHECK_EQ(names.size(), size_t(41));
	if (names.size() == 41) {
		CHECK_EQ(names[0], std::wstring(L"CAP_CHOWN"));
		CHECK_EQ(names[21], std::wstring(L"CAP_SYS_ADMIN"));
		CHECK_EQ(names[40], std::wstring(L"CAP_CHECKPOINT_RESTORE"));
	}
	names = WslProtocol::CapabilityNames(1ull << 45 | 1ull << 12);
	CHECK(names == std::vector<std::wstring>({ L"CAP_NET_ADMIN", L"CAP_45" }));
	// SIGHUP (1), SIGINT (2), SIGCHLD (17), SIGRTMIN (34), SIGRTMIN+2 (36); 32 is glibc's own
	names = WslProtocol::SignalNames(1ull << 0 | 1ull << 1 | 1ull << 16 | 1ull << 31 | 1ull << 33 | 1ull << 35);
	CHECK(names == std::vector<std::wstring>({ L"HUP", L"INT", L"CHLD", L"SIG32", L"RTMIN+0", L"RTMIN+2" }));
	CHECK(!WslProtocol::ParseMask(L"").has_value() && !WslProtocol::ParseMask(L"12g").has_value());
	CHECK(!WslProtocol::ParseMask(L"00000000000000000").has_value());
	// a line before the header, or shorter than its first column, is no limit
	CHECK(!WslProtocol::ParseLimitLine("Max cpu time  unlimited", "").has_value());
	CHECK(!WslProtocol::ParseLimitLine("Max", "Limit                     Soft Limit           Hard Limit           Units").has_value());
	CHECK_EQ(WslProtocol::RequestLine(false, 7, WslDetailKind::Status | WslDetailKind::Threads), std::string("- hu 7\n"));
	// gone
	frame = WslProtocol::ParseFrame(WithFrameEnd("#J 4242\n#G\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->StatusAccess == WslAccess::Gone && frame->Details->Status.empty());
}

TEST(Wsl_ParseFrameNamespaces) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	// a service with a mount namespace of its own, which called unshare for its children's PID namespace; on v1 too
	auto frame = WslProtocol::ParseFrame(WithFrameEnd(
		"#X 300\n"
		"=4:cpu,cpuacct:/a:b\n"
		"=1:name=systemd:/init.scope\n"
		"=0::/system.slice/dbus.service\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/1/ns/mnt -> mnt:[4026532407]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:36 /proc/1/ns/pid -> pid:[4026532409]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/1/ns/pid_for_children -> pid:[4026532409]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/300/ns/uts -> uts:[4026532408]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/300/ns/mnt -> mnt:[4026532413]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/300/ns/pid -> pid:[4026532409]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/300/ns/pid_for_children -> pid:[4026532500]\n"
		"#E\n"), system);
	CHECK(frame && frame->Details);
	if (!frame || !frame->Details)
		return;
	auto& d = *frame->Details;
	CHECK(d.Pid == 300 && d.Kinds == WslDetailKind::Namespaces && d.NamespacesAccess == WslAccess::Ok);
	CHECK_EQ(d.Cgroups.size(), size_t(3));
	if (d.Cgroups.size() == 3) {
		// the path may hold colons
		CHECK(d.Cgroups[0].Controllers == L"cpu,cpuacct" && d.Cgroups[0].Path == L"/a:b");
		CHECK(d.Cgroups[1].Controllers == L"name=systemd" && d.Cgroups[1].Path == L"/init.scope");
		CHECK(d.Cgroups[2].Controllers.empty() && d.Cgroups[2].Path == L"/system.slice/dbus.service");
	}
	CHECK_EQ(d.Namespaces.size(), size_t(3));
	if (d.Namespaces.size() == 3) {
		auto& mnt = d.Namespaces[0], & pid = d.Namespaces[1], & uts = d.Namespaces[2];
		CHECK(mnt.Type == L"mnt" && mnt.Id == 4026532413 && mnt.InitId == 4026532407);
		CHECK_EQ(WslProtocol::NamespaceText(mnt), std::wstring(L"4026532413 (not PID 1's)"));
		CHECK(pid.Type == L"pid" && pid.ChildrenId == 4026532500);
		CHECK_EQ(WslProtocol::NamespaceText(pid), std::wstring(L"4026532409 (same as PID 1's), new children: 4026532500"));
		// PID 1's couldn't be read: nothing said about it
		CHECK_EQ(WslProtocol::NamespaceText(uts), std::wstring(L"4026532408"));
	}
	CHECK_EQ(WslProtocol::NamespaceName(L"mnt"), std::wstring(L"Mount"));
	CHECK_EQ(WslProtocol::NamespaceName(L"later"), std::wstring(L"later"));
	CHECK_EQ(WslProtocol::RequestLine(false, 7, WslDetailKind::Namespaces | WslDetailKind::Threads), std::string("- hc 7\n"));

	// PID 1 itself: listed twice, each namespace once, and not compared
	frame = WslProtocol::ParseFrame(WithFrameEnd("#X 1\n=0::/init.scope\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/1/ns/net -> net:[4026531833]\n"
		"lrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/1/ns/net -> net:[4026531833]\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->Namespaces.size() == 1
		&& WslProtocol::NamespaceText(frame->Details->Namespaces[0]) == L"4026531833");
	// another user's, the helper not root: the links without targets; the control group is anyone's
	frame = WslProtocol::ParseFrame(WithFrameEnd("#X 1\n=0::/init.scope\nlrwxrwxrwx 1 0 0 0 Dec 19 12:53 /proc/1/ns/net\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->NamespacesAccess == WslAccess::Denied && frame->Details->Cgroups.size() == 1);
	frame = WslProtocol::ParseFrame(WithFrameEnd("#X 4242\n#G\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->NamespacesAccess == WslAccess::Gone);
}

TEST(Wsl_StatusRows) {
	WslDetails d;
	d.Status = { { L"Name", L"sshd" }, { L"Uid", L"0\t1000\t0\t1000" }, { L"Gid", L"0\t0\t0\t0" }, { L"Groups", L"" },
		{ L"CapEff", L"0000000000000000" }, { L"CapPrm", L"000001ffffffffff" }, { L"CapBnd", L"0000000000003000" },
		{ L"Seccomp", L"2" }, { L"SigQ", L"1/63304" }, { L"SigIgn", L"0000000000001000" },
		{ L"SigBlk", L"000000de00000001" } };
	std::unordered_map<uint32_t, std::wstring> users{ { 0, L"root" }, { 1000, L"pavel" } };
	auto rows = CWslStatusPage::MakeRows(d, &users);
	auto value = [&](PCWSTR name) {
		auto it = std::ranges::find_if(rows, [&](auto& r) { return !r.Header && r.Name == name; });
		return it == rows.end() ? std::wstring(L"(none)") : it->Value;
	};
	// the IDs that differ each named; all four the same once
	CHECK_EQ(value(L"User"), std::wstring(L"real: root (0), effective: pavel (1000), saved: root (0), file system: pavel (1000)"));
	CHECK_EQ(value(L"Group"), std::wstring(L"0"));
	CHECK_EQ(value(L"Supplementary groups"), std::wstring(L"None"));
	CHECK_EQ(value(L"Effective"), std::wstring(L"None"));
	CHECK_EQ(value(L"Permitted"), std::wstring(L"All (41)"));
	CHECK_EQ(value(L"Bounding"), std::wstring(L"2: CAP_NET_ADMIN, CAP_NET_RAW"));
	CHECK_EQ(value(L"Seccomp"), std::wstring(L"Filter"));
	CHECK_EQ(value(L"Queued"), std::wstring(L"1 of 63304"));
	CHECK_EQ(value(L"Ignored"), std::wstring(L"PIPE"));
	// real-time signals in a row as a range, two as they are
	CHECK_EQ(value(L"Blocked"), std::wstring(L"HUP, RTMIN+0 to RTMIN+3, RTMIN+5, RTMIN+6"));
	// fields the kernel didn't give have no row
	CHECK_EQ(value(L"Ambient"), std::wstring(L"(none)"));
	// then every field, the tabs as spaces
	auto all = std::ranges::find_if(rows, [](auto& r) { return r.Header && r.Name == L"All Fields"; });
	CHECK(all != rows.end() && rows.end() - all == 12);
	CHECK_EQ(value(L"Uid"), std::wstring(L"0 1000 0 1000"));
}

TEST(Wsl_TerminalAndLinks) {
	// the kernel's device numbers: major in bits 8-19, minor in bits 0-7 and 20-31
	CHECK_EQ(WslProtocol::TerminalName(0), std::wstring());
	CHECK_EQ(WslProtocol::TerminalName(34817), std::wstring(L"pts/1"));
	CHECK_EQ(WslProtocol::TerminalName((137 << 8) | 44), std::wstring(L"pts/300"));
	CHECK_EQ(WslProtocol::TerminalName((4 << 8) | 1), std::wstring(L"tty1"));
	CHECK_EQ(WslProtocol::TerminalName((4 << 8) | 64), std::wstring(L"ttyS0"));
	CHECK_EQ(WslProtocol::TerminalName((5 << 8) | 1), std::wstring(L"console"));
	CHECK_EQ(WslProtocol::TerminalName(229 << 8), std::wstring(L"hvc0"));
	CHECK_EQ(WslProtocol::TerminalName((136 << 8) | (1 << 20)), std::wstring(L"pts/256"));

	auto link = WslProtocol::ParseLinkLine("lrwxrwxrwx 1 0 0 0 Dec  5 15:36 /proc/1/exe -> /usr/lib/systemd/systemd");
	CHECK(link && link->Pid == 1 && link->Name == "exe" && link->Target == L"/usr/lib/systemd/systemd");
	link = WslProtocol::ParseLinkLine("lrwxrwxrwx 1 1000 1000 0 Dec  5 20:25 /proc/302/cwd -> /home/zodia/my files");
	CHECK(link && link->Pid == 302 && link->Name == "cwd" && link->Target == L"/home/zodia/my files");
	link = WslProtocol::ParseLinkLine("lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/1/ns/pid -> pid:[4026532235]");
	CHECK(link && link->Name == "ns/pid" && link->Target == L"pid:[4026532235]");
	// a link that can't be read (a kernel thread's exe, another user's when not root): no target
	CHECK(!WslProtocol::ParseLinkLine("lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/2/exe"));
	CHECK(!WslProtocol::ParseLinkLine("total 0"));
}

TEST(Wsl_ParseFrameStatusLinksCgroup) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	auto text = std::string(Frame);
	// the memory lines among the Uid lines, as grep -H prints them
	// a process with a group of its own in another's session, on a terminal (pts/1)
	text.insert(text.find("#U\n"),
		"400 (vim) S 300 400 300 34817 400 4194560 10 0 0 0 0 0 0 0 20 0 1 0 900200 2957312 300 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
	auto at = text.find("#C\n");
	text.insert(at,
		"/proc/1/status:RssAnon:\t    3772 kB\n"
		"/proc/1/status:RssFile:\t   12152 kB\n"
		"/proc/1/status:RssShmem:\t       4 kB\n"
		"/proc/1/status:VmSwap:\t      16 kB\n"
		"/proc/1816/status:RssAnon:\t     544 kB\n"
		"#L\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/1/cwd -> /\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 15:36 /proc/1/exe -> /usr/lib/systemd/systemd\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/1/ns/pid -> pid:[4026532235]\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/2/exe -> /init\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/300/exe -> /usr/bin/tmux (deleted)\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/300/ns/pid -> pid:[4026532999]\n"
		"lrwxrwxrwx 1 0 0 0 Dec  5 20:25 /proc/301/exe\n"
		"#O\n"
		"/proc/1/cgroup:0::/init.scope\n"
		"/proc/300/cgroup:0::/user.slice/user-1000.slice/session-c1.scope\n");
	auto frame = WslProtocol::ParseFrame(text, system);
	CHECK(frame.has_value());
	if (!frame)
		return;
	auto find = [&](uint32_t pid) -> WslProcess const* {
		auto it = std::ranges::find(frame->Processes, pid, &WslProcess::Pid);
		return it == frame->Processes.end() ? nullptr : &*it;
	};
	auto init = find(1), wsl = find(2), tmux = find(300), zombie = find(301), polkitd = find(1816);
	CHECK(init && wsl && tmux && zombie && polkitd);
	if (!init || !wsl || !tmux || !zombie || !polkitd)
		return;
	// the Uid lines still give the users
	CHECK_EQ(init->User, std::wstring(L"root"));
	CHECK(init->HasMemory && init->RssAnon == 3772ull * 1024 && init->RssFile == 12152ull * 1024 && init->RssShmem == 4096 && init->Swap == 16ull * 1024);
	CHECK(polkitd->HasMemory && polkitd->RssAnon == 544ull * 1024 && polkitd->RssFile == 0);
	CHECK(!zombie->HasMemory);
	CHECK_EQ(init->Executable, std::wstring(L"/usr/lib/systemd/systemd"));
	CHECK_EQ(init->WorkingDirectory, std::wstring(L"/"));
	CHECK_EQ(init->PidNamespace, 4026532235ull);
	CHECK_EQ(init->Cgroup, std::wstring(L"/init.scope"));
	CHECK(!init->IsWslInit() && wsl->IsWslInit());
	CHECK_EQ(tmux->Executable, std::wstring(L"/usr/bin/tmux (deleted)"));
	CHECK_EQ(tmux->PidNamespace, 4026532999ull);
	CHECK_EQ(tmux->Cgroup, std::wstring(L"/user.slice/user-1000.slice/session-c1.scope"));
	CHECK(zombie->Executable.empty() && zombie->Cgroup.empty() && zombie->PidNamespace == 0);
	// the stat's process group, session and terminal
	CHECK(tmux->ProcessGroup == 300 && tmux->Session == 300 && tmux->Terminal == 0);
	CHECK(polkitd->ProcessGroup == 1816 && polkitd->Session == 1816);
	// a shell's child: its own group, the shell's session, its terminal
	auto vim = find(400);
	CHECK(vim && vim->ProcessGroup == 400 && vim->Session == 300);
	CHECK(vim && WslProtocol::TerminalName(vim->Terminal) == L"pts/1");
	// the command lines after the new sections, as before
	CHECK_EQ(tmux->CommandLine, std::wstring(L"tmux new -s work"));
}

TEST(Wsl_SignalsAndNice) {
	auto signals = WslDistros::Signals();
	CHECK(!signals.empty());
	// by number, each name once
	CHECK(std::ranges::is_sorted(signals, {}, &WslSignal::Number));
	std::unordered_set<std::wstring> names;
	for (auto& sig : signals)
		names.insert(sig.Name);
	CHECK_EQ(names.size(), signals.size());
	auto number = [&](PCWSTR name) {
		auto it = std::ranges::find_if(signals, [&](auto& sig) { return wcscmp(sig.Name, name) == 0; });
		return it == signals.end() ? -1 : it->Number;
	};
	CHECK(number(L"KILL") == 9 && number(L"TERM") == 15 && number(L"CONT") == 18 && number(L"STOP") == 19);
	// out of range: refused before wsl.exe runs (no distribution needed)
	std::wstring error;
	CHECK(!WslDistros::Renice(L"no-such-distro", 1, 20, error) && !error.empty());
	CHECK(!WslDistros::Renice(L"no-such-distro", 1, -21, error));
}

// a sleep that a wsl.exe holds (a process outlives its wsl.exe only as a service): renice it, stop it, continue it and
// kill it, each seen in the root helper's frames
TEST(Wsl_LiveSignalsAndRenice) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	auto& distro = running->front();
	auto command = L"wsl.exe -d " + distro + L" -u root --exec /bin/sh -c \"echo $$; exec sleep 60\"";
	auto pipe = ::_wpopen(command.c_str(), L"r");
	CHECK(pipe != nullptr);
	if (!pipe)
		return;
	char line[64]{};
	uint32_t pid = ::fgets(line, sizeof(line), pipe) ? (uint32_t)atoi(line) : 0;
	CHECK(pid != 0);
	WslProcessMonitor monitor;
	CHECK(monitor.Start(distro, true));
	// waits for a frame where the sleep satisfies the condition (gone: nullptr)
	auto wait = [&](auto condition) {
		for (int i = 0; i < 50; i++) {
			if (monitor.GetSystem())
				monitor.Request();
			::Sleep(200);
			if (auto frame = monitor.TakeFrame()) {
				auto it = std::ranges::find(frame->Processes, pid, &WslProcess::Pid);
				if (condition(it == frame->Processes.end() ? nullptr : &*it))
					return true;
			}
		}
		return false;
	};
	std::wstring error;
	if (pid) {
		CHECK(wait([](WslProcess const* p) { return p && p->Name == L"sleep" && p->Nice == 0; }));
		CHECK(WslDistros::Renice(distro, pid, 7, error));
		CHECK(wait([](WslProcess const* p) { return p && p->Nice == 7; }));
		CHECK(WslDistros::Signal(distro, pid, L"STOP", error));
		CHECK(wait([](WslProcess const* p) { return p && p->State == L'T'; }));
		CHECK(WslDistros::Signal(distro, pid, L"CONT", error));
		CHECK(wait([](WslProcess const* p) { return p && p->State == L'S'; }));
		CHECK(WslDistros::Signal(distro, pid, L"KILL", error));
		CHECK(wait([](WslProcess const* p) { return p == nullptr; }));
		// gone: kill and renice say so
		CHECK(!WslDistros::Signal(distro, pid, L"TERM", error) && !error.empty());
		printf("  a gone process: %ls\n", error.c_str());
		CHECK(!WslDistros::Renice(distro, pid, 1, error));
	}
	::_pclose(pipe);
}

// the tables' lines as Ubuntu 26.04's systemd-resolved (PID 87) had them
TEST(Wsl_ParseSocketLine) {
	// headers
	CHECK(!WslProtocol::ParseSocketLine("/proc/87/net/tcp:  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode"));
	CHECK(!WslProtocol::ParseSocketLine("/proc/87/net/unix:Num       RefCount Protocol Flags    Type St Inode Path"));
	CHECK(!WslProtocol::ParseSocketLine("/proc/87/net/netlink:sk               Eth Pid        Groups   Rmem     Wmem     Dump  Locks    Drops    Inode"));
	CHECK(!WslProtocol::ParseSocketLine("socket:[13382]"));

	auto s = WslProtocol::ParseSocketLine("/proc/87/net/tcp:   3: 3500007F:0035 00000000:0000 0A 00000000:00000000 00:00000000 00000000   989        0 13388 1 ffff8d34e7952e40 100 0 0 10 5                     ");
	CHECK(s && s->Kind == WslSocketKind::Tcp && !s->IPv6);
	if (s) {
		CHECK_EQ(s->LocalAddress, std::wstring(L"127.0.0.53"));
		CHECK_EQ(s->LocalPort, 53u);
		CHECK_EQ(s->RemoteAddress, std::wstring(L"0.0.0.0"));
		CHECK(s->Listening && s->Uid == 989 && s->Inode == 13388);
		CHECK_EQ(std::wstring(WslProtocol::SocketStateName(*s)), std::wstring(L"Listen"));
		CHECK_EQ(std::wstring(WslProtocol::SocketKindName(*s)), std::wstring(L"TCP"));
	}
	s = WslProtocol::ParseSocketLine("/proc/87/net/tcp:   7: 0100007F:8213 0100007F:8EB8 01 0000000A:00000002 00:00000000 00000000  1000        0 13924 1 ffff8d3778d12500 20 4 10 10 16");
	CHECK(s && s->LocalPort == 0x8213 && s->RemoteAddress == L"127.0.0.1" && s->RemotePort == 0x8EB8 && !s->Listening);
	CHECK(s && s->SendQueue == 10 && s->ReceiveQueue == 2);
	CHECK(s && std::wstring(WslProtocol::SocketStateName(*s)) == L"Established");
	s = WslProtocol::ParseSocketLine("/proc/87/net/tcp6:   0: 00000000000000000000000000000000:0016 00000000000000000000000000000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 16589 1 ffff8d36068b9380 100 0 0 10 0");
	CHECK(s && s->IPv6 && s->LocalAddress == L"::" && s->LocalPort == 22 && std::wstring(WslProtocol::SocketKindName(*s)) == L"TCP6");
	// ::1, an IPv4-mapped address, a run of zeros inside
	s = WslProtocol::ParseSocketLine("/proc/1/net/tcp6:   1: 00000000000000000000000001000000:0277 0000000000000000FFFF00000100000A:C350 01 00000000:00000000 00:00000000 00000000     0        0 777 1 0 20 4 10 10 16");
	CHECK(s && s->LocalAddress == L"::1" && s->RemoteAddress == L"::ffff:10.0.0.1");
	s = WslProtocol::ParseSocketLine("/proc/1/net/tcp6:   2: 000080FE00000000FF0A1502FEA8B7AA:0277 B80D0120000000000000000001000000:0050 01 00000000:00000000 00:00000000 00000000     0        0 778 1 0 20 4 10 10 16");
	CHECK(s && s->LocalAddress == L"fe80::215:aff:aab7:a8fe" && s->RemoteAddress == L"2001:db8::1");
	s = WslProtocol::ParseSocketLine("/proc/87/net/udp: 6051: 3600007F:0035 00000000:0000 07 00000000:00000000 00:00000000 00000000   989        0 13389 2 ffff8d34e793c980 0         ");
	CHECK(s && s->Kind == WslSocketKind::Udp && s->LocalAddress == L"127.0.0.54" && s->LocalPort == 53 && s->Inode == 13389);
	CHECK(s && std::wstring(WslProtocol::SocketStateName(*s)).empty() && !s->Listening);

	s = WslProtocol::ParseSocketLine("/proc/87/net/unix:ffff8d349ad27080: 00000002 00000000 00010000 0001 01 33267 /run/WSL/1_interop");
	CHECK(s && s->Kind == WslSocketKind::Unix && s->LocalAddress == L"/run/WSL/1_interop" && s->Listening && s->UnixType == 1 && s->Inode == 33267);
	CHECK(s && std::wstring(WslProtocol::SocketStateName(*s)) == L"Listening" && std::wstring(WslProtocol::UnixTypeName(s->UnixType)) == L"Stream");
	s = WslProtocol::ParseSocketLine("/proc/87/net/unix:ffff8d34e72dec00: 00000002 00000000 00000000 0002 01 40387 @15233593564356809768");
	CHECK(s && s->LocalAddress == L"@15233593564356809768" && s->UnixType == 2 && !s->Listening);
	CHECK(s && std::wstring(WslProtocol::SocketStateName(*s)) == L"Unconnected");
	// unnamed, and a path with a space
	s = WslProtocol::ParseSocketLine("/proc/87/net/unix:ffff8d34e7866300: 00000002 00000000 00000000 0002 03 21652");
	CHECK(s && s->LocalAddress.empty() && s->Inode == 21652 && std::wstring(WslProtocol::SocketStateName(*s)) == L"Connected");
	s = WslProtocol::ParseSocketLine("/proc/87/net/unix:ffff8d34e7866301: 00000002 00000000 00000000 0001 03 21653 /tmp/my socket  ");
	CHECK(s && s->LocalAddress == L"/tmp/my socket");

	s = WslProtocol::ParseSocketLine("/proc/87/net/netlink:ffff8d3487b66800 0   87         00000111 0        0        0     2        0        13382   ");
	CHECK(s && s->Kind == WslSocketKind::Netlink && s->LocalAddress == L"Route" && s->LocalPort == 87 && s->Inode == 13382);
}

TEST(Wsl_ParseFrameNetwork) {
	WslSystem system;
	WslProtocol::ParseHeader(Header, system);
	auto frame = WslProtocol::ParseFrame(WithFrameEnd(
		"#N 87\n"
		"socket:[13363]\n"
		"socket:[13388]\n"
		"socket:[13382]\n"
		"socket:[33267]\n"
		"socket:[13388]\n"
		"/proc/87/net/tcp:  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode\n"
		"/proc/87/net/tcp:   3: 3500007F:0035 00000000:0000 0A 00000000:00000000 00:00000000 00000000   989        0 13388 1 ffff8d34e7952e40 100 0 0 10 5\n"
		"/proc/87/net/tcp:   4: 00000000:0016 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 9365 1 ffff8d35d89dd340 100 0 0 10 0\n"
		"/proc/87/net/unix:Num       RefCount Protocol Flags    Type St Inode Path\n"
		"/proc/87/net/unix:ffff8d349ad27080: 00000002 00000000 00010000 0001 01 33267 /run/WSL/1_interop\n"
		"/proc/87/net/netlink:sk               Eth Pid        Groups   Rmem     Wmem     Dump  Locks    Drops    Inode\n"
		"/proc/87/net/netlink:ffff8d3487b66800 0   87         00000111 0        0        0     2        0        13382\n"
		"#E\n"), system);
	CHECK(frame && frame->Details);
	if (!frame || !frame->Details)
		return;
	auto& d = *frame->Details;
	CHECK(d.Kinds == WslDetailKind::Network && d.NetworkAccess == WslAccess::Ok);
	// the process's only, in its descriptors' order, each once; 13363 in no table read
	CHECK_EQ(d.Sockets.size(), size_t(4));
	if (d.Sockets.size() == 4) {
		CHECK(d.Sockets[0].Kind == WslSocketKind::Other && d.Sockets[0].Inode == 13363);
		CHECK(d.Sockets[1].Kind == WslSocketKind::Tcp && d.Sockets[1].LocalPort == 53);
		CHECK(d.Sockets[2].Kind == WslSocketKind::Netlink);
		CHECK(d.Sockets[3].Kind == WslSocketKind::Unix && d.Sockets[3].LocalAddress == L"/run/WSL/1_interop");
	}
	frame = WslProtocol::ParseFrame(WithFrameEnd("#N 1\n#A\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->NetworkAccess == WslAccess::Denied && frame->Details->Sockets.empty());
	frame = WslProtocol::ParseFrame(WithFrameEnd("#N 4242\n#G\n#E\n"), system);
	CHECK(frame && frame->Details && frame->Details->NetworkAccess == WslAccess::Gone);
}

// the distribution actions on a name wsl.exe doesn't have: each fails with its message, and nothing real is touched
// (Shutdown isn't run: it would end every distribution)
TEST(Wsl_LiveDistroActionsRefused) {
	if (WslDistros::Enum().empty()) {
		printf("  no distribution installed\n");
		return;
	}
	std::wstring error;
	CHECK(!WslDistros::Start(L"WinSysLive-no-such-distro", error) && !error.empty());
	printf("  Start: %ls\n", error.substr(0, error.find(L'\n')).c_str());
	error.clear();
	CHECK(!WslDistros::Terminate(L"WinSysLive-no-such-distro", error) && !error.empty());
	error.clear();
	CHECK(!WslDistros::SetDefault(L"WinSysLive-no-such-distro", error) && !error.empty());
	// the default is still one of the installed
	CHECK(std::ranges::count_if(WslDistros::Enum(), [](auto& d) { return d.Default; }) == 1);
}

// a distribution's details as kali-linux's script printed them
TEST(Wsl_ParseDistroDetails) {
	WslDistroDetails d;
	CHECK(WslDistros::ParseDetails(
		"#K\n6.18.58.1-microsoft-standard-WSL2\n"
		"#O\nPRETTY_NAME=\"Kali GNU/Linux Rolling\"\nNAME=\"Kali GNU/Linux\"\nVERSION_ID=\"2026.3\"\nVERSION_CODENAME=kali-rolling\nID=kali\n"
		"#W\n[boot]\nsystemd=true\n"
		"#D\n/dev/sde        1055762868 4298348 997761048       1% /\n"
		"#I\nsystemd\n"
		"#C\n32\n"
		"#M\nMemTotal:       64595088 kB\n"
		"#U\npavel\n"
		"#E\n", d));
	CHECK_EQ(d.Kernel, std::wstring(L"6.18.58.1-microsoft-standard-WSL2"));
	CHECK_EQ(d.PrettyName, std::wstring(L"Kali GNU/Linux Rolling"));
	CHECK_EQ(d.VersionId, std::wstring(L"2026.3"));
	CHECK(d.HasWslConf && d.WslConf.size() == 1);
	if (d.WslConf.size() == 1) {
		CHECK_EQ(d.WslConf[0].first, std::wstring(L"boot.systemd"));
		CHECK_EQ(d.WslConf[0].second, std::wstring(L"true"));
	}
	CHECK_EQ(d.DiskTotal, 1055762868ull * 1024);
	CHECK_EQ(d.DiskUsed, 4298348ull * 1024);
	CHECK_EQ(d.DiskAvailable, 997761048ull * 1024);
	CHECK_EQ(d.Init, std::wstring(L"systemd"));
	CHECK_EQ(d.Processors, 32u);
	CHECK_EQ(d.MemoryTotal, 64595088ull * 1024);
	CHECK_EQ(d.DefaultUser, std::wstring(L"pavel"));
	// no wsl.conf, an unquoted name, no user (root's uid is 0: none in passwd for an unknown one)
	WslDistroDetails e;
	CHECK(WslDistros::ParseDetails("#K\n5.15\n#O\nPRETTY_NAME=Alpine\n#W\n#D\n#I\ninit\n#C\n4\n#M\n#U\n#E\n", e));
	CHECK(!e.HasWslConf && e.WslConf.empty() && e.PrettyName == L"Alpine" && e.DefaultUser.empty() && e.Init == L"init");
	// cut short (wsl.exe's error instead): not details
	WslDistroDetails f;
	CHECK(!WslDistros::ParseDetails("#K\n5.15\n#O\n", f));
	CHECK(!WslDistros::ParseDetails("There is no distribution with the supplied name.\r\n", f));
}

TEST(Wsl_ParseConfig) {
	auto v = WslDistros::ParseConfig(L"# a comment\r\n[wsl2]\r\nmemory = 8GB\r\n  processors=4 \r\n; another\r\n\r\nkernelCommandLine = a=b c\r\n[experimental]\r\nautoMemoryReclaim=gradual\r\nnot a pair\r\n");
	CHECK_EQ(v.size(), size_t(4));
	if (v.size() == 4) {
		CHECK(v[0].first == L"wsl2.memory" && v[0].second == L"8GB");
		CHECK(v[1].first == L"wsl2.processors" && v[1].second == L"4");
		CHECK(v[2].first == L"wsl2.kernelCommandLine" && v[2].second == L"a=b c");
		CHECK(v[3].first == L"experimental.autoMemoryReclaim" && v[3].second == L"gradual");
	}
	// a key before any section
	v = WslDistros::ParseConfig(L"key=value");
	CHECK(v.size() == 1 && v[0].first == L"key");
	CHECK(WslDistros::ParseConfig(L"").empty());
}

TEST(Wsl_DiskImagePath) {
	WslDistro d;
	d.BasePath = L"\\\\?\\C:\\Users\\me\\AppData\\Local\\Docker\\wsl\\main";
	d.VhdFileName = L"ext4.vhdx";
	CHECK_EQ(d.DiskImagePath(), std::wstring(L"C:\\Users\\me\\AppData\\Local\\Docker\\wsl\\main\\ext4.vhdx"));
	d.BasePath = L"C:\\wsl\\kali\\";
	CHECK_EQ(d.DiskImagePath(), std::wstring(L"C:\\wsl\\kali\\ext4.vhdx"));
	d.Version = 1;
	CHECK(d.DiskImagePath().empty());
}

TEST(Wsl_LiveDistroDetails) {
	auto distros = WslDistros::Enum();
	for (auto& d : distros) {
		CHECK(!d.Id.empty());
		// a WSL 2 distribution's disk image is there
		if (auto path = d.DiskImagePath(); !path.empty())
			CHECK(::GetFileAttributes(path.c_str()) != INVALID_FILE_ATTRIBUTES);
	}
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	auto it = std::ranges::find(distros, running->front(), &WslDistro::Name);
	CHECK(it != distros.end());
	if (it == distros.end())
		return;
	WslDistroDetails details;
	std::wstring error;
	CHECK(WslDistros::GetDetails(it->Name, it->DefaultUid, details, error));
	printf("  %ls: %ls, kernel %ls, init %ls, %u processors, user %ls, %llu of %llu MB used\n", it->Name.c_str(), details.PrettyName.c_str(),
		details.Kernel.c_str(), details.Init.c_str(), details.Processors, details.DefaultUser.c_str(), details.DiskUsed >> 20, details.DiskTotal >> 20);
	CHECK(!details.Kernel.empty() && details.Processors > 0 && details.MemoryTotal > 0 && details.DiskTotal > 0);
	CHECK(it->DefaultUid == 0 || !details.DefaultUser.empty());
}

// the find script's output as kali-linux printed it
TEST(Wsl_ParseFindOutput) {
	const char output[] =
		"#S 56194\n"
		"#P 1 systemd\n"
		"total 0\n"
		"#X\n"
		"#P 302 bash\n"
		"total 0\n"
		"lrwx------ 1 pavel pavel 64 Dec  5 19:47 0 -> /dev/pts/1\n"
		"lrwx------ 1 pavel pavel 64 Dec  5 19:47 255 -> /dev/pts/1\n"
		"l-wx------ 1 pavel pavel 64 Dec  5 19:47 3 -> /var/log/My Log.txt\n"
		"#X\n"
		"\n"
		"[heap]\n"
		"[stack]\n"
		"/usr/bin/bash\n"
		"/usr/lib/x86_64-linux-gnu/libc.so.6\n"
		"[vdso]\n"
		"#P 400 tmux: server\n"
		"lrwx------ 1 root root 64 Dec  5 19:47 4 -> socket:[13363]\n"
		"#X\n"
		"/usr/lib/x86_64-linux-gnu/libc.so.6\n"
		"#P 56194 sh\n"
		"lr-x------ 1 root root 64 Dec  5 19:47 0 -> /usr/lib/x86_64-linux-gnu/libc.so.6\n"
		"#X\n"
		"/usr/lib/x86_64-linux-gnu/libc.so.6\n"
		"#E\n";
	// libc: the two processes' mappings, not the script's shell's
	auto found = WslDistros::ParseFindOutput(output, L"LIBC.so");
	CHECK(found && found->size() == 2);
	if (found && found->size() == 2) {
		CHECK((*found)[0].Pid == 302 && (*found)[0].Mapped && (*found)[0].ProcessName == L"bash");
		CHECK((*found)[1].Pid == 400 && (*found)[1].ProcessName == L"tmux: server");
	}
	// a descriptor, with a space in its path
	found = WslDistros::ParseFindOutput(output, L"my log");
	CHECK(found && found->size() == 1 && !(*found)[0].Mapped && (*found)[0].Fd == 3 && (*found)[0].Path == L"/var/log/My Log.txt");
	found = WslDistros::ParseFindOutput(output, L"socket:[");
	CHECK(found && found->size() == 1 && (*found)[0].Pid == 400 && (*found)[0].Fd == 4);
	// everything: no pseudo-paths, no empty ones
	found = WslDistros::ParseFindOutput(output, L"");
	// bash's three descriptors and two files, tmux's socket and libc
	CHECK(found && found->size() == 7);
	CHECK(found && std::ranges::none_of(*found, [](auto& f) { return f.Path.empty() || f.Path.starts_with(L'[') || f.Pid == 56194; }));
	// nothing matches: complete, empty
	found = WslDistros::ParseFindOutput(output, L"no such file");
	CHECK(found && found->empty());
	// cut short, or wsl.exe's message: not an answer
	CHECK(!WslDistros::ParseFindOutput("#S 1\n#P 2 x\n", L""));
	CHECK(!WslDistros::ParseFindOutput("There is no distribution with the supplied name.\r\n", L""));
}

TEST(Wsl_LiveFindFiles) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	std::vector<WslFoundFile> found;
	std::wstring error;
	CHECK(WslDistros::FindFiles(running->front(), L"libc.so", found, error));
	auto mapped = std::ranges::count_if(found, [](auto& f) { return f.Mapped; });
	printf("  libc.so in %ls: %zu found, %lld mapped\n", running->front().c_str(), found.size(), (long long)mapped);
	CHECK(mapped > 0);
	CHECK(std::ranges::all_of(found, [](auto& f) { return f.Pid != 0 && !f.ProcessName.empty(); }));
	CHECK(!WslDistros::FindFiles(L"WinSysLive-no-such-distro", L"x", found, error) && !error.empty());
}

// the units script's output as kali-linux's systemd 261 printed it (properties in systemd's order, not -p's)
TEST(Wsl_ParseUnits) {
	const char output[] =
		"#S\n"
		"Id=cron.service\n"
		"Description=Regular background program processing daemon\n"
		"LoadState=loaded\n"
		"ActiveState=active\n"
		"SubState=running\n"
		"FragmentPath=/usr/lib/systemd/system/cron.service\n"
		"UnitFileState=enabled\n"
		"ExecMainStartTimestamp=Sat 2026-12-05 15:36:13 EST\n"
		"MainPID=188\n"
		"MemoryCurrent=532480\n"
		"TasksCurrent=1\n"
		"\n"
		"Id=apparmor.service\n"
		"Description=apparmor.service\n"
		"LoadState=not-found\n"
		"ActiveState=inactive\n"
		"SubState=dead\n"
		"UnitFileState=\n"
		"ExecMainStartTimestamp=\n"
		"MainPID=0\n"
		"MemoryCurrent=[not set]\n"
		"TasksCurrent=18446744073709551615\n"
		"\n"
		"Id=Systemd-Failed.service\n"
		"Description=Something that failed\n"
		"LoadState=loaded\n"
		"ActiveState=failed\n"
		"SubState=failed\n"
		"MainPID=0\n"
		"#F\n"
		"cron.service                                 enabled         enabled\n"
		"ssh.service                                  disabled        disabled\n"
		"sshd@.service                                indirect        disabled\n"
		"sshd-unix-local@.service                     alias           -\n"
		"dbus-org.freedesktop.hostname1.service       alias           -\n"
		"getty@tty1.service                           enabled\n"
		"#E\n";
	std::vector<WslUnit> units;
	bool systemd = false;
	CHECK(WslDistros::ParseUnits(output, units, systemd) && systemd);
	// three loaded, ssh and an instance installed; no templates or aliases; by name, case aside
	CHECK_EQ(units.size(), 5u);
	if (units.size() == 5) {
		CHECK(units[0].Name == L"apparmor.service" && units[0].Load == L"not-found" && units[0].Memory == 0 && units[0].Tasks == 0);
		auto& cron = units[1];
		CHECK(cron.Name == L"cron.service" && cron.Active == L"active" && cron.Sub == L"running" && cron.UnitFile == L"enabled");
		CHECK(cron.MainPid == 188 && cron.Memory == 532480 && cron.Tasks == 1);
		CHECK(cron.Path == L"/usr/lib/systemd/system/cron.service" && cron.Started == L"Sat 2026-12-05 15:36:13 EST");
		CHECK(cron.Description == L"Regular background program processing daemon");
		CHECK(units[2].Name == L"getty@tty1.service" && units[2].Load.empty() && units[2].UnitFile == L"enabled");
		CHECK(units[3].Name == L"ssh.service" && units[3].Load.empty() && units[3].UnitFile == L"disabled" && units[3].Active == L"inactive");
		// the last block, without a blank line after it
		CHECK(units[4].Name == L"Systemd-Failed.service" && units[4].Active == L"failed");
	}
	// systemd isn't init
	CHECK(!WslDistros::ParseUnits("#N\n", units, systemd) && !systemd);
	// cut short, or wsl.exe's message
	CHECK(!WslDistros::ParseUnits("#S\nId=cron.service\n", units, systemd) && systemd);
	CHECK(!WslDistros::ParseUnits("There is no distribution with the supplied name.\r\n", units, systemd) && systemd);
}

TEST(Wsl_UnitNames) {
	CHECK(WslDistros::IsValidUnitName(L"cron.service"));
	CHECK(WslDistros::IsValidUnitName(L"getty@tty1.service"));
	CHECK(WslDistros::IsValidUnitName(L"systemd-fsck@dev-disk-by\\x2duuid-1234.service"));
	CHECK(WslDistros::IsValidUnitName(L"user-runtime-dir@1000.service"));
	CHECK(!WslDistros::IsValidUnitName(L".service"));
	CHECK(!WslDistros::IsValidUnitName(L"cron"));
	CHECK(!WslDistros::IsValidUnitName(L"cron.timer"));
	CHECK(!WslDistros::IsValidUnitName(L"--force.service"));
	CHECK(!WslDistros::IsValidUnitName(L"a b.service"));
	CHECK(!WslDistros::IsValidUnitName(L"a;reboot;.service"));
	CHECK(!WslDistros::IsValidUnitName(L"a\".service"));
	std::wstring error;
	CHECK(!WslDistros::ControlUnit(L"WinSysLive-no-such-distro", L"x y.service", WslUnitAction::Start, error) && error.starts_with(L"Not a service"));
}

TEST(Wsl_LiveUnits) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	auto& distro = running->front();
	std::vector<WslUnit> units;
	std::wstring error;
	if (!WslDistros::GetUnits(distro, units, error)) {
		printf("  %ls: %ls\n", distro.c_str(), error.c_str());
		CHECK(error == L"systemd isn't running in this distribution");
		return;
	}
	auto active = std::ranges::count_if(units, [](auto& u) { return u.Active == L"active"; });
	printf("  %ls: %zu units, %lld active\n", distro.c_str(), units.size(), (long long)active);
	CHECK(active > 0);
	CHECK(std::ranges::all_of(units, [](auto& u) { return WslDistros::IsValidUnitName(u.Name); }));
	// a running service has its main process
	CHECK(std::ranges::any_of(units, [](auto& u) { return u.Sub == L"running" && u.MainPid > 1; }));
	// a unit that isn't there: systemctl's message (no change to the distribution)
	CHECK(!WslDistros::ControlUnit(distro, L"winsyslive-no-such-unit.service", WslUnitAction::Start, error) && !error.empty());
	printf("  start of a missing unit: %ls\n", error.c_str());
	CHECK(!WslDistros::GetUnits(L"WinSysLive-no-such-distro", units, error) && !error.empty());
}

TEST(Wsl_ParseCgroups) {
	const char output[] =
		"#S 900\n"
		".\n"
		"./system.slice\n"
		"./system.slice/dbus-:1.2-org.x@0.service\n"
		"./system.slice/cron.service\n"
		"./init.scope\n"
		"./gone/child\n"
		"#V\n"
		"./cgroup.controllers:cpuset cpu io memory hugetlb pids rdma\n"
		"./memory.current:239087616\n"
		"./init.scope/cgroup.type:domain\n"
		"./init.scope/cgroup.procs:900\n"
		"./init.scope/cgroup.procs:902\n"
		"./init.scope/cgroup.procs:2\n"
		"./init.scope/cgroup.procs:1\n"
		"./init.scope/cgroup.procs:1\n"
		"./init.scope/cgroup.procs:0\n"
		"./system.slice/memory.max:max\n"
		"./system.slice/pids.max:max\n"
		"./system.slice/cpu.max:max 100000\n"
		"./system.slice/cgroup.events:populated 1\n"
		"./system.slice/cgroup.events:frozen 0\n"
		"./system.slice/dbus-:1.2-org.x@0.service/cgroup.procs:129\n"
		"./system.slice/dbus-:1.2-org.x@0.service/cpu.stat:usage_usec 218033731\n"
		"./system.slice/dbus-:1.2-org.x@0.service/cpu.stat:user_usec 123345886\n"
		"./system.slice/dbus-:1.2-org.x@0.service/cpu.max:150000 100000\n"
		"./system.slice/dbus-:1.2-org.x@0.service/cpu.weight:100\n"
		"./system.slice/dbus-:1.2-org.x@0.service/memory.max:1048576\n"
		"./system.slice/dbus-:1.2-org.x@0.service/memory.peak:4096\n"
		"./system.slice/dbus-:1.2-org.x@0.service/memory.swap.current:8192\n"
		"./system.slice/dbus-:1.2-org.x@0.service/pids.current:3\n"
		"./system.slice/dbus-:1.2-org.x@0.service/pids.max:0\n"
		"./system.slice/dbus-:1.2-org.x@0.service/cgroup.events:frozen 1\n"
		"./made.later/cgroup.procs:129\n"
		"#C\n"
		"/proc/1/comm:systemd\n"
		"/proc/2/comm:init-systemd(ka\n"
		"/proc/129/comm:dbus: daemon\n"
		"/proc/900/comm:sh\n"
		"#E\n";
	std::vector<WslCgroupNode> groups;
	bool cgroup2 = false;
	CHECK(WslDistros::ParseCgroups(output, groups, cgroup2) && cgroup2);
	// a group whose parent is gone, or made after the folders were listed, left out; by path
	CHECK_EQ(groups.size(), size_t(5));
	if (groups.size() == 5) {
		auto& root = groups[0], & init = groups[1], & slice = groups[2], & cron = groups[3], & dbus = groups[4];
		CHECK(root.Path == L"/" && root.Parent == -1 && root.Memory == 239087616 && root.Controllers.ends_with(L"pids rdma"));
		CHECK(init.Path == L"/init.scope" && init.Parent == 0 && init.Type == L"domain");
		// by PID, each once; the script's shell and what it ran, gone since, left out
		CHECK_EQ(init.Processes.size(), size_t(2));
		if (init.Processes.size() == 2)
			CHECK(init.Processes[0].Pid == 1 && init.Processes[0].Name == L"systemd" && init.Processes[1].Pid == 2);
		CHECK(slice.Path == L"/system.slice" && !slice.MemoryLimit && !slice.TaskLimit && !slice.CpuLimit && !slice.Frozen);
		CHECK(cron.Path == L"/system.slice/cron.service" && cron.Parent == 2 && cron.TotalProcesses == 0);
		// a name with colons
		CHECK(dbus.Path == L"/system.slice/dbus-:1.2-org.x@0.service" && dbus.Parent == 2 && dbus.Frozen);
		CHECK(dbus.Processes.size() == 1 && dbus.Processes[0].Name == L"dbus: daemon");
		CHECK(dbus.CpuMicroseconds == 218033731 && dbus.CpuLimit == 1.5 && dbus.CpuWeight == 100);
		CHECK(dbus.MemoryLimit == 1048576ull && dbus.PeakMemory == 4096 && dbus.Swap == 8192);
		// a limit of 0 is one
		CHECK(dbus.Tasks == 3 && dbus.TaskLimit == 0ull);
		// the totals go up the tree
		CHECK(slice.Processes.empty() && slice.TotalProcesses == 1 && root.TotalProcesses == 3);
	}
	// cut short, and without cgroup v2
	CHECK(!WslDistros::ParseCgroups("#S 1\n.\n#V\n", groups, cgroup2) && cgroup2);
	CHECK(!WslDistros::ParseCgroups("#N\n", groups, cgroup2) && !cgroup2);
}

TEST(Wsl_LiveCgroups) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	std::vector<WslCgroupNode> groups;
	std::wstring error;
	for (auto& distro : *running) {
		if (!WslDistros::GetCgroups(distro, groups, error)) {
			printf("  %ls: %ls\n", distro.c_str(), error.c_str());
			CHECK(error == L"this distribution has no cgroup v2 hierarchy");
			continue;
		}
		CHECK(!groups.empty() && groups[0].Path == L"/");
		printf("  %ls: %zu groups, %u processes, %llu MB\n", distro.c_str(), groups.size(), groups[0].TotalProcesses, groups[0].Memory >> 20);
		// PID 1 is in one of them, once
		size_t inits = 0;
		for (auto& g : groups)
			inits += std::ranges::count(g.Processes, 1u, &WslCgroupProcess::Pid);
		CHECK_EQ(inits, size_t(1));
		// with systemd: its groups, with their CPU time
		if (groups.size() > 1)
			CHECK(std::ranges::any_of(groups, [](auto& g) { return g.Parent >= 0 && g.CpuMicroseconds > 0; }));
	}
	CHECK(!WslDistros::GetCgroups(L"WinSysLive-no-such-distro", groups, error) && !error.empty());
}

namespace {
	// two namespaces in the distribution's (4026532409), and one in each: the first's shown by lsns or not
	std::string PidNamespacesOutput(const char* lsns) {
		return std::string("#S 900\n") + lsns +
			"#L\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/1/ns/pid -> pid:[4026532409]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/50/ns/pid -> pid:[4026532409]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/100/ns/pid -> pid:[4026532500]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/101/ns/pid -> pid:[4026532500]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/102/ns/pid -> pid:[4026532300]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/200/ns/pid -> pid:[4026532600]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/201/ns/pid -> pid:[4026532200]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/300/ns/pid -> pid:[4026532700]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/900/ns/pid -> pid:[4026532409]\n"
			"lrwxrwxrwx 1 0 0 0 Dec 19 16:00 /proc/901/ns/pid -> pid:[4026532409]\n"
			"#V\n"
			"/proc/1/status:Name:\tsystemd\n/proc/1/status:PPid:\t0\n/proc/1/status:NSpid:\t1\n"
			"/proc/50/status:Name:\tmy: daemon\n/proc/50/status:PPid:\t1\n/proc/50/status:NSpid:\t50\n"
			"/proc/100/status:Name:\tsh\n/proc/100/status:PPid:\t50\n/proc/100/status:NSpid:\t100\t1\n"
			"/proc/101/status:Name:\tunshare\n/proc/101/status:PPid:\t100\n/proc/101/status:NSpid:\t101\t7\n"
			"/proc/102/status:Name:\tsleep\n/proc/102/status:PPid:\t101\n/proc/102/status:NSpid:\t102\t8\t1\n"
			"/proc/200/status:Name:\tbash\n/proc/200/status:PPid:\t50\n/proc/200/status:NSpid:\t200\t1\n"
			"/proc/201/status:Name:\ttop\n/proc/201/status:PPid:\t200\n/proc/201/status:NSpid:\t201\t2\t1\n"
			"/proc/900/status:Name:\tsh\n/proc/900/status:PPid:\t2\n/proc/900/status:NSpid:\t900\n"
			"/proc/901/status:Name:\tgrep\n/proc/901/status:PPid:\t900\n/proc/901/status:NSpid:\t901\n"
			"#C\n"
			"==> /proc/1/cmdline <==\n"
			"/sbin/init \n"
			"==> /proc/102/cmdline <==\n"
			"sleep 60 \n"
			"#E\n";
	}
}

TEST(Wsl_ParsePidNamespaces) {
	std::vector<WslPidNamespace> ns;
	auto find = [&](uint64_t id) { return std::ranges::find(ns, id, &WslPidNamespace::Id); };
	auto parent = [&](uint64_t id) { return ns[find(id)->Parent].Id; };
	// lsns tells the parents: not those of the processes' tree here
	auto full = PidNamespacesOutput("4026532409 0\n4026532500 4026532409\n4026532600 4026532409\n4026532300 4026532600\n4026532200 4026532500\n");
	CHECK(WslDistros::ParsePidNamespaces(full, ns));
	// a process gone before its status (300) makes none
	CHECK_EQ(ns.size(), size_t(5));
	if (ns.size() == 5) {
		CHECK(ns[0].Id == 4026532409 && ns[0].Parent == -1 && ns[0].Level == 0);
		// without the script's shell and what it ran
		CHECK_EQ(ns[0].Processes.size(), size_t(2));
		CHECK_EQ(ns[0].TotalProcesses, 7u);
		CHECK(ns[0].Processes[1].Name == L"my: daemon");
		CHECK(ns[0].GetInit() && ns[0].GetInit()->CommandLine == L"/sbin/init");
		for (int i = 1; i < 5; i++)
			CHECK(ns[i].Parent >= 0 && ns[i].Parent < i && !ns[i].ParentGuessed);
		CHECK_EQ(parent(4026532300), 4026532600ull);
		CHECK_EQ(parent(4026532200), 4026532500ull);
		auto inner = find(4026532300);
		CHECK_EQ(inner->Level, 2u);
		CHECK(inner->GetInit() && inner->GetInit()->Pids == (std::vector<uint32_t>{ 102, 8, 1 }) && inner->GetInit()->CommandLine == L"sleep 60");
		auto sh = find(4026532500);
		CHECK(sh->Processes.size() == 2 && sh->TotalProcesses == 3 && sh->GetInit()->Name == L"sh");
	}
	// without them: certain below the distribution's own, the likely one by the processes' tree further down
	CHECK(WslDistros::ParsePidNamespaces(PidNamespacesOutput(""), ns));
	if (ns.size() == 5) {
		CHECK(parent(4026532500) == 4026532409 && !find(4026532500)->ParentGuessed);
		CHECK(parent(4026532600) == 4026532409 && !find(4026532600)->ParentGuessed);
		CHECK(parent(4026532300) == 4026532500 && find(4026532300)->ParentGuessed);
		CHECK(parent(4026532200) == 4026532600 && find(4026532200)->ParentGuessed);
	}
	else
		CHECK_EQ(ns.size(), size_t(5));
	// cut
	CHECK(!WslDistros::ParsePidNamespaces(full.substr(0, full.size() - 3), ns));
	CHECK(!WslDistros::ParsePidNamespaces("", ns));
}

TEST(Wsl_LivePidNamespaces) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	std::vector<WslPidNamespace> ns;
	std::wstring error;
	for (auto& distro : *running) {
		// a namespace in a namespace, held by this wsl.exe; they end with their sleep
		auto command = L"wsl.exe -d " + distro + L" -u root --exec unshare -pf sh -c \"unshare -pf sleep 7.25; true\"";
		STARTUPINFO si{ sizeof(si) };
		PROCESS_INFORMATION pi{};
		CHECK(::CreateProcess(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi));
		::Sleep(1500);
		auto ok = WslDistros::GetPidNamespaces(distro, ns, error);
		auto ended = ::WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0;
		::WaitForSingleObject(pi.hProcess, 15000);
		::CloseHandle(pi.hThread);
		::CloseHandle(pi.hProcess);
		if (!ok)
			printf("  %ls: %ls\n", distro.c_str(), error.c_str());
		CHECK(ok && !ns.empty());
		if (!ok || ns.empty())
			continue;
		printf("  %ls: %zu namespaces, %u processes\n", distro.c_str(), ns.size(), ns[0].TotalProcesses);
		CHECK(ns[0].GetInit() && ns[0].GetInit()->Pids[0] == 1);
		if (ended) {
			printf("  %ls: no unshare\n", distro.c_str());
			continue;
		}
		auto inner = std::ranges::find_if(ns, [](auto& n) { return n.GetInit() && n.GetInit()->CommandLine == L"sleep 7.25"; });
		CHECK(inner != ns.end());
		if (inner != ns.end()) {
			CHECK_EQ(inner->Level, 2u);
			CHECK(!inner->ParentGuessed);
			auto& outer = ns[inner->Parent];
			CHECK(outer.Level == 1 && outer.Parent == 0 && outer.TotalProcesses == outer.Processes.size() + 1);
			CHECK(outer.GetInit() && outer.GetInit()->CommandLine.starts_with(L"sh -c"));
		}
	}
	CHECK(!WslDistros::GetPidNamespaces(L"WinSysLive-no-such-distro", ns, error) && !error.empty());
}

// the ports script's output, its lines as kali-linux printed them
TEST(Wsl_ParsePorts) {
	const char output[] =
		"#S\n"
		"/proc/net/tcp:  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode\n"
		"/proc/net/tcp:   0: 0100007F:8C63 00000000:0000 0A 00000000:00000000 00:00000000 00000000  1000        0 13269 1 ffff8d3775666f00 100 0 0 10 0\n"
		"/proc/net/tcp:   4: 00000000:0016 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 9365 1 ffff8d35d89dd340 100 0 0 10 0\n"
		"/proc/net/tcp:   7: 0100007F:8C63 0100007F:D431 06 00000000:00000000 03:00000F2A 00000000     0        0 0 3 ffff8d35d89dd341\n"
		"/proc/net/tcp6:   0: 00000000000000000000000000000000:0016 00000000000000000000000000000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 9367 1 ffff8d35d89dd342 100 0 0 10 0\n"
		"/proc/net/udp:   sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode ref pointer drops\n"
		"/proc/net/udp:  1234: 3500007F:0035 00000000:0000 07 00000000:00000000 00:00000000 00000000   989        0 13387 2 ffff8d34e7952e43 0\n"
		"#P 1 systemd\n"
		"socket:[52623]\n"
		"#P 273 node server\n"
		"socket:[13269]\n"
		"socket:[13269]\n"
		"#P 280 node\n"
		"socket:[13269]\n"
		"#P 91 systemd-resolve\n"
		"socket:[13387]\n"
		"#E\n";
	auto ports = WslDistros::ParsePorts(output);
	CHECK(ports.has_value());
	if (!ports)
		return;
	// 13269 held by two processes (once each, though one holds it twice); the others once
	CHECK_EQ(ports->size(), 6u);
	auto held = std::ranges::count_if(*ports, [](auto& p) { return p.Socket.Inode == 13269; });
	CHECK_EQ(held, 2);
	auto node = std::ranges::find_if(*ports, [](auto& p) { return p.Pid == 273; });
	CHECK(node != ports->end() && node->ProcessName == L"node server" && node->Socket.Listening && node->Socket.LocalPort == 35939
		&& node->Socket.LocalAddress == L"127.0.0.1");
	// ssh's listeners, held by a process of another distribution: no process here
	auto ssh = std::ranges::count_if(*ports, [](auto& p) { return p.Socket.LocalPort == 22 && p.Pid == 0; });
	CHECK_EQ(ssh, 2);
	auto v6 = std::ranges::find_if(*ports, [](auto& p) { return p.Socket.Inode == 9367; });
	CHECK(v6 != ports->end() && v6->Socket.IPv6 && v6->Socket.LocalAddress == L"::");
	// TIME_WAIT: no inode, no process
	auto closing = std::ranges::find_if(*ports, [](auto& p) { return p.Socket.State == 6; });
	CHECK(closing != ports->end() && closing->Pid == 0 && closing->Socket.RemotePort == 54321);
	auto dns = std::ranges::find_if(*ports, [](auto& p) { return p.Socket.Kind == WslSocketKind::Udp; });
	CHECK(dns != ports->end() && dns->Pid == 91 && dns->Socket.LocalPort == 53 && dns->Socket.LocalAddress == L"127.0.0.53");
	// cut short, or wsl.exe's message
	CHECK(!WslDistros::ParsePorts("#S\n/proc/net/tcp:   0: 0100007F:8C63 00000000:0000 0A 0:0 0:0 0 0 0 1 1\n"));
	CHECK(!WslDistros::ParsePorts("There is no distribution with the supplied name.\r\n"));
}

TEST(Wsl_ParsePortProxy) {
	WslPortProxy proxy;
	CHECK(WslDistros::ParsePortProxy(L"0.0.0.0/8080", L"172.20.1.2/80", proxy));
	CHECK(proxy.ListenAddress == L"0.0.0.0" && proxy.ListenPort == 8080 && proxy.ConnectAddress == L"172.20.1.2" && proxy.ConnectPort == 80);
	CHECK(WslDistros::ParsePortProxy(L"::/22", L"wsl.local/2222", proxy));
	CHECK(proxy.ListenAddress == L"::" && proxy.ListenPort == 22 && proxy.ConnectAddress == L"wsl.local" && proxy.ConnectPort == 2222);
	CHECK(WslDistros::ParsePortProxy(L"*/443", L"127.0.0.1/8443", proxy) && proxy.ListenAddress == L"*");
	CHECK(!WslDistros::ParsePortProxy(L"0.0.0.0", L"1.2.3.4/80", proxy));
	CHECK(!WslDistros::ParsePortProxy(L"0.0.0.0/", L"1.2.3.4/80", proxy));
	CHECK(!WslDistros::ParsePortProxy(L"/80", L"1.2.3.4/80", proxy));
	CHECK(!WslDistros::ParsePortProxy(L"0.0.0.0/80", L"1.2.3.4/70000", proxy));
	CHECK(!WslDistros::ParsePortProxy(L"0.0.0.0/8x", L"1.2.3.4/80", proxy));
}

TEST(Wsl_LivePorts) {
	auto proxies = WslDistros::GetPortProxies();
	printf("  %zu portproxy rules\n", proxies.size());
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	std::vector<WslPort> ports;
	std::wstring error;
	CHECK(WslDistros::GetPorts(running->front(), ports, error));
	auto listening = std::ranges::count_if(ports, [](auto& p) { return p.Socket.Listening; });
	auto held = std::ranges::count_if(ports, [](auto& p) { return p.Pid != 0; });
	printf("  %ls: %zu sockets, %lld listening, %lld held by its processes\n", running->front().c_str(), ports.size(), (long long)listening, (long long)held);
	CHECK(held > 0);
	CHECK(std::ranges::all_of(ports, [](auto& p) { return p.Socket.Kind == WslSocketKind::Tcp || p.Socket.Kind == WslSocketKind::Udp; }));
	CHECK(!WslDistros::GetPorts(L"WinSysLive-no-such-distro", ports, error) && !error.empty());
}

TEST(Wsl_DistroHistory) {
	WslDistroHistory history;
	uint64_t count = 0;
	CHECK(history.GetSince(count).empty() && count == 0);
	auto sample = [](int i) {
		WslDistroSample s;
		s.Running = true;
		s.Processes = i;
		return s;
	};
	for (int i = 1; i <= 5; i++)
		history.Push(sample(i));
	// all at first, oldest first
	auto got = history.GetSince(count);
	CHECK(got.size() == 5 && got.front().Processes == 1 && got.back().Processes == 5 && count == 5);
	// nothing new
	CHECK(history.GetSince(count).empty() && count == 5);
	history.Push(sample(6));
	history.Push(sample(7));
	got = history.GetSince(count);
	CHECK(got.size() == 2 && got[0].Processes == 6 && got[1].Processes == 7 && count == 7);
	// past the capacity: the newest Capacity, to a reader far behind or new
	for (int i = 8; i <= 300; i++)
		history.Push(sample(i));
	got = history.GetSince(count);
	CHECK_EQ(got.size(), WslDistroHistory::Capacity);
	CHECK(got.back().Processes == 300 && got.front().Processes == 300 - (int)WslDistroHistory::Capacity + 1);
	uint64_t fresh = 0;
	got = history.GetSince(fresh);
	CHECK(got.size() == WslDistroHistory::Capacity && fresh == 300 && history.GetCount() == 300);
	// a count from the future (none can be): nothing, and the real count
	uint64_t ahead = 1000;
	CHECK(history.GetSince(ahead).empty() && ahead == 300);
}

TEST(Wsl_LiveHelper) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	auto& distro = running->front();
	CHECK(std::ranges::any_of(WslDistros::Enum(), [&](auto& d) { return d.Name == distro; }));
	WslProcessMonitor monitor;
	CHECK(monitor.Start(distro));
	std::optional<WslFrame> frame;
	for (int i = 0; i < 50 && !frame; i++) {
		if (monitor.GetSystem())
			monitor.Request();
		::Sleep(200);
		frame = monitor.TakeFrame();
	}
	CHECK(frame.has_value());
	if (frame) {
		auto system = monitor.GetSystem();
		printf("  %ls: %zu processes\n", distro.c_str(), frame->Processes.size());
		CHECK(!frame->Processes.empty());
		CHECK(std::ranges::any_of(frame->Processes, [](auto& p) { return p.Pid == 1; }));
		// the helper isn't among them
		CHECK(system && std::ranges::none_of(frame->Processes, [&](auto& p) { return p.Pid == system->HelperPid || p.ParentPid == system->HelperPid; }));
		CHECK(!frame->HasThreads);
	}
	// with the threads: every process has its main thread, every thread a process in the frame
	frame.reset();
	for (int i = 0; i < 50 && !(frame && frame->HasThreads); i++) {
		monitor.Request(true);
		::Sleep(200);
		frame = monitor.TakeFrame();
	}
	CHECK(frame && frame->HasThreads);
	if (frame && frame->HasThreads) {
		printf("  %zu threads\n", frame->Threads.size());
		std::unordered_set<uint32_t> pids;
		for (auto& p : frame->Processes)
			pids.insert(p.Pid);
		std::unordered_set<uint32_t> mains;
		for (auto& t : frame->Threads)
			if (t.Tid == t.Pid)
				mains.insert(t.Pid);
		CHECK(frame->Threads.size() >= frame->Processes.size());
		// a process may start or end between the helper's reads: most, not all
		size_t withMain = std::ranges::count_if(frame->Processes, [&](auto& p) { return mains.contains(p.Pid); });
		CHECK(withMain + 3 >= frame->Processes.size());
		size_t orphans = std::ranges::count_if(frame->Threads, [&](auto& t) { return !pids.contains(t.Pid); });
		CHECK(orphans <= 3);
	}
	monitor.Stop();
	CHECK(!monitor.IsRunning());
}

// the details as root (every process's), and as the default user (its own only)
TEST(Wsl_LiveDetails) {
	auto running = WslDistros::GetRunning();
	if (!running || running->empty()) {
		printf("  no running distribution\n");
		return;
	}
	auto& distro = running->front();
	auto details = [](WslProcessMonitor& monitor, uint32_t pid, WslDetailKind kinds) -> std::optional<WslDetails> {
		for (int i = 0; i < 50; i++) {
			if (monitor.GetSystem())
				monitor.Request(false, pid, kinds);
			::Sleep(200);
			if (auto frame = monitor.TakeFrame(); frame && frame->Details)
				return frame->Details;
		}
		return {};
	};
	auto all = WslDetailKind::Maps | WslDetailKind::Files | WslDetailKind::Threads;
	{
		WslProcessMonitor root;
		CHECK(root.Start(distro, true));
		auto d = details(root, 1, all);
		CHECK(d.has_value());
		if (d) {
			auto modules = d->GetModules();
			printf("  %ls as root, PID 1: %zu mappings, %zu modules, %zu descriptors, %zu threads\n", distro.c_str(),
				d->Mappings.size(), modules.size(), d->Files.size(), d->Threads.size());
			CHECK(d->Pid == 1 && d->Kinds == all);
			CHECK(d->MapsAccess == WslAccess::Ok && d->FilesAccess == WslAccess::Ok && d->ThreadsAccess == WslAccess::Ok);
			CHECK(!d->Mappings.empty());
			CHECK(std::ranges::any_of(modules, [](auto& m) { return m.Executable && m.Path.starts_with(L'/'); }));
			CHECK(!d->Files.empty());
			CHECK(std::ranges::all_of(d->Files, [](auto& f) { return f.HasInfo; }));
			CHECK(std::ranges::any_of(d->Threads, [](auto& t) { return t.Tid == 1 && t.Pid == 1; }));
			// root sees where init sleeps
			CHECK(std::ranges::any_of(d->Threads, [](auto& t) { return !t.WaitChannel.empty(); }));
		}
		// its environment and memory
		auto more = WslDetailKind::Environment | WslDetailKind::Memory;
		d = details(root, 1, more);
		CHECK(d && d->Kinds == more && d->EnvironmentAccess == WslAccess::Ok && d->MemoryAccess == WslAccess::Ok);
		if (d) {
			uint64_t rss = 0;
			for (auto& r : d->Regions)
				rss += r.Rss;
			printf("  PID 1's environment: %zu variables; memory: %zu regions, %llu K resident\n", d->Environment.size(), d->Regions.size(), rss / 1024);
			CHECK(!d->Regions.empty() && rss > 0);
			CHECK(std::ranges::all_of(d->Environment, [](auto& v) { return !v.first.empty(); }));
		}
		// its status and limits: anyone's
		d = details(root, 1, WslDetailKind::Status);
		CHECK(d && d->Kinds == WslDetailKind::Status && d->StatusAccess == WslAccess::Ok);
		if (d) {
			auto caps = WslProtocol::ParseMask(d->GetStatus(L"CapEff"));
			printf("  PID 1's status: %zu fields, %zu limits, %zu effective capabilities\n", d->Status.size(), d->Limits.size(),
				WslProtocol::CapabilityNames(caps.value_or(0)).size());
			CHECK(!d->GetStatus(L"Name").empty() && d->GetStatus(L"Pid") == L"1" && caps && *caps != 0);
			CHECK(d->Limits.size() >= 16);
			CHECK(std::ranges::any_of(d->Limits, [](auto& l) { return l.Name == L"Max open files" && l.Units == L"files" && !l.Hard.empty(); }));
		}
		// its control group and namespaces
		d = details(root, 1, WslDetailKind::Namespaces);
		CHECK(d && d->Kinds == WslDetailKind::Namespaces && d->NamespacesAccess == WslAccess::Ok);
		if (d) {
			for (auto& ns : d->Namespaces)
				printf("  PID 1's %ls namespace: %ls\n", WslProtocol::NamespaceName(ns.Type).c_str(), WslProtocol::NamespaceText(ns).c_str());
			CHECK(!d->Cgroups.empty() && d->Cgroups.back().Path.starts_with(L'/'));
			CHECK(d->Namespaces.size() >= 7 && std::ranges::all_of(d->Namespaces, [](auto& ns) { return ns.Id != 0; }));
		}
		// its sockets: systemd has Unix ones at least
		d = details(root, 1, WslDetailKind::Network);
		CHECK(d && d->NetworkAccess == WslAccess::Ok);
		if (d) {
			auto unix = std::ranges::count_if(d->Sockets, [](auto& s) { return s.Kind == WslSocketKind::Unix; });
			printf("  PID 1's sockets: %zu, %lld Unix\n", d->Sockets.size(), (long long)unix);
			CHECK(unix > 0);
		}
		// every process's smaps_rollup: root reads init's
		std::optional<WslFrame> rolled;
		for (int i = 0; i < 50 && !(rolled && rolled->HasRollup); i++) {
			root.Request(false, 0, WslDetailKind::None, true);
			::Sleep(200);
			rolled = root.TakeFrame();
		}
		CHECK(rolled && rolled->HasRollup);
		if (rolled && rolled->HasRollup) {
			auto init = std::ranges::find(rolled->Processes, 1u, &WslProcess::Pid);
			CHECK(init != rolled->Processes.end() && init->HasRollup && init->Pss > 0 && init->Uss > 0 && init->Pss <= init->ResidentBytes);
			if (init != rolled->Processes.end())
				printf("  PID 1: PSS %llu K, USS %llu K, dirty %llu K\n", init->Pss / 1024, init->Uss / 1024, init->Dirty / 1024);
		}
		// a PID nothing has
		d = details(root, 99999999, all | more | WslDetailKind::Network | WslDetailKind::Status | WslDetailKind::Namespaces);
		CHECK(d && d->NamespacesAccess == WslAccess::Gone);
		CHECK(d && d->StatusAccess == WslAccess::Gone);
		CHECK(d && d->MapsAccess == WslAccess::Gone && d->FilesAccess == WslAccess::Gone && d->ThreadsAccess == WslAccess::Gone);
		CHECK(d && d->EnvironmentAccess == WslAccess::Gone && d->MemoryAccess == WslAccess::Gone && d->NetworkAccess == WslAccess::Gone);
	}
	WslProcessMonitor user;
	CHECK(user.Start(distro));
	auto d = details(user, 1, all);
	CHECK(d.has_value());
	if (d) {
		// init is root's: not allowed unless the default user is root (docker-desktop's)
		printf("  as the default user, PID 1's maps: %s\n", d->MapsAccess == WslAccess::Ok ? "read" : d->MapsAccess == WslAccess::Denied ? "not allowed" : "gone");
		CHECK(d->MapsAccess != WslAccess::Gone);
		CHECK(d->FilesAccess == d->MapsAccess);
		CHECK(d->MapsAccess != WslAccess::Denied || (d->Mappings.empty() && d->Files.empty()));
		// init's environment and smaps are as its maps
		auto e = details(user, 1, WslDetailKind::Environment | WslDetailKind::Memory);
		CHECK(e && e->EnvironmentAccess == d->MapsAccess && e->MemoryAccess == d->MapsAccess);
		auto n = details(user, 1, WslDetailKind::Network);
		CHECK(n && n->NetworkAccess == d->MapsAccess);
		// the threads' stat is anyone's
		CHECK(d->ThreadsAccess == WslAccess::Ok && !d->Threads.empty());
	}
}

// WslChanges on made-up frames: the first frame the baseline (or not, for a distribution seen stopped), a start, an
// exit, a PID reused (an exit and a start), and the CPU as a share of the VM's ticks since the frame before
TEST(Wsl_Changes) {
	auto process = [](uint32_t pid, uint64_t start, uint64_t ticks, PCWSTR name) {
		WslProcess p;
		p.Pid = pid;
		p.ParentPid = 1;
		p.StartTicks = start;
		p.UserTicks = ticks;
		p.Name = name;
		return p;
	};
	WslFrame f1;
	f1.UptimeSeconds = 100;
	f1.ReadTime = 133000000000000000LL;
	f1.CpuTotalTicks = 1000;
	f1.Processes = { process(1, 0, 50, L"init"), process(10, 500, 20, L"bash") };
	WslChanges changes;
	changes.Apply(f1, 100);
	CHECK(changes.GetStarted().empty());
	CHECK(changes.GetExited().empty());
	CHECK(!changes.GetCpu(0));

	// a second later: init used 40 of the VM's 400 ticks; bash exited; nginx started; PID 10 reused by a later process
	WslFrame f2 = f1;
	f2.UptimeSeconds = 101;
	f2.ReadTime += 10000000;
	f2.CpuTotalTicks = 1400;
	f2.Processes = { process(1, 0, 90, L"init"), process(10, 9950, 0, L"python3"), process(20, 9900, 5, L"nginx") };
	changes.Apply(f2, 100);
	CHECK_EQ(changes.GetStarted().size(), size_t(2));
	if (changes.GetStarted().size() == 2) {
		CHECK_EQ(f2.Processes[changes.GetStarted()[0]].Name, std::wstring(L"python3"));
		CHECK_EQ(f2.Processes[changes.GetStarted()[1]].Name, std::wstring(L"nginx"));
	}
	CHECK_EQ(changes.GetExited().size(), size_t(1));
	if (changes.GetExited().size() == 1) {
		auto& e = changes.GetExited()[0];
		CHECK_EQ(e.Pid, 10u);
		CHECK_EQ(e.Name, std::wstring(L"bash"));
		// started 95 seconds before the first frame (500 ticks at 100 a second, uptime 100)
		CHECK_EQ(e.Start, f1.ReadTime - 95 * 10000000LL);
	}
	CHECK(changes.GetCpu(0).has_value());
	if (auto cpu = changes.GetCpu(0))
		CHECK(std::abs(*cpu - 10.0) < 0.001);
	CHECK(!changes.GetCpu(1));	// new: no frame before
	CHECK(!changes.GetCpu(5));	// out of range

	// a distribution seen stopped: its first frame's processes started with it
	WslChanges booted;
	booted.Apply(f1, 100, false);
	CHECK_EQ(booted.GetStarted().size(), size_t(2));
}
