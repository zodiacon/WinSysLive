#include "pch.h"
#include "TestFramework.h"
#include <evntrace.h>
#include <evntprov.h>
#include <WinSys/EtwSessions.h>

using namespace WinSys;

// EtwSessions' providers: EnumerateTraceGuidsEx(TraceGuidQueryInfo)'s buffer parsed (a provider's instances, each with
// the sessions that enabled it), and live: a provider this process registers, found with its process, and, when this
// process may start a session (administrators, Performance Log Users), that session enabling it

namespace {
	// a TRACE_GUID_INFO with two instances: PID 100 enabled by loggers 7 and (not enabled) 8, PID 200 by logger 9
	std::vector<BYTE> MakeGuidInfo() {
		size_t first = sizeof(TRACE_PROVIDER_INSTANCE_INFO) + 2 * sizeof(TRACE_ENABLE_INFO);
		size_t second = sizeof(TRACE_PROVIDER_INSTANCE_INFO) + sizeof(TRACE_ENABLE_INFO);
		std::vector<BYTE> buffer(sizeof(TRACE_GUID_INFO) + first + second);
		auto info = reinterpret_cast<TRACE_GUID_INFO*>(buffer.data());
		info->InstanceCount = 2;
		auto a = reinterpret_cast<TRACE_PROVIDER_INSTANCE_INFO*>(info + 1);
		a->NextOffset = (ULONG)first;
		a->EnableCount = 2;
		a->Pid = 100;
		auto ae = reinterpret_cast<TRACE_ENABLE_INFO*>(a + 1);
		ae[0].IsEnabled = 1;
		ae[0].Level = TRACE_LEVEL_INFORMATION;
		ae[0].LoggerId = 7;
		ae[0].MatchAnyKeyword = 0x10;
		ae[1].IsEnabled = 0;
		ae[1].LoggerId = 8;
		auto b = reinterpret_cast<TRACE_PROVIDER_INSTANCE_INFO*>(reinterpret_cast<BYTE*>(a) + first);
		b->NextOffset = 0;
		b->EnableCount = 1;
		b->Pid = 200;
		auto be = reinterpret_cast<TRACE_ENABLE_INFO*>(b + 1);
		be[0].IsEnabled = 1;
		be[0].Level = TRACE_LEVEL_VERBOSE;
		be[0].LoggerId = 9;
		be[0].MatchAnyKeyword = 0xFF;
		be[0].MatchAllKeyword = 0x3;
		return buffer;
	}
}

TEST(Etw_ParseGuidInfo) {
	auto buffer = MakeGuidInfo();
	auto instances = EtwSessions::ParseGuidInfo(buffer.data(), buffer.size());
	CHECK_EQ(instances.size(), size_t(2));
	if (instances.size() != 2)
		return;
	CHECK_EQ(instances[0].Pid, 100u);
	// the entry that isn't enabled is left out
	CHECK_EQ(instances[0].Enables.size(), size_t(1));
	CHECK(instances[0].Enables[0].LoggerId == 7 && instances[0].Enables[0].Level == TRACE_LEVEL_INFORMATION && instances[0].Enables[0].MatchAnyKeyword == 0x10);
	CHECK_EQ(instances[1].Pid, 200u);
	CHECK(instances[1].Enables.size() == 1 && instances[1].Enables[0].LoggerId == 9 && instances[1].Enables[0].MatchAllKeyword == 0x3);
	// cut inside the second instance's entry: the first only
	auto cut = EtwSessions::ParseGuidInfo(buffer.data(), buffer.size() - 8);
	CHECK(cut.size() == 1 && cut[0].Pid == 100);
	// no instance, or too short for the header
	TRACE_GUID_INFO none{};
	CHECK(EtwSessions::ParseGuidInfo(&none, sizeof(none)).empty());
	CHECK(EtwSessions::ParseGuidInfo(buffer.data(), 4).empty());
	CHECK(EtwSessions::ParseGuidInfo(nullptr, 100).empty());
}

TEST(Etw_LiveProviders) {
	GUID guid;
	CHECK(SUCCEEDED(::CoCreateGuid(&guid)));
	REGHANDLE reg = 0;
	CHECK_EQ(::EventRegister(&guid, nullptr, nullptr, &reg), (ULONG)ERROR_SUCCESS);
	auto pid = ::GetCurrentProcessId();
	auto find = [&](EtwState const& state, GUID const& id) -> EtwProvider const* {
		auto it = std::ranges::find_if(state.Providers, [&](auto& p) { return p.Id == id; });
		return it == state.Providers.end() ? nullptr : &*it;
	};

	auto state = EtwSessions::Read();
	auto registered = std::ranges::count_if(state.Providers, [](auto& p) { return !p.Pids.empty(); });
	auto enabled = std::ranges::count_if(state.Providers, [](auto& p) { return !p.Sessions.empty(); });
	printf("  %zu providers, %lld registered, %lld enabled; %zu sessions%s\n", state.Providers.size(), (long long)registered, (long long)enabled,
		state.Sessions.size(), state.SessionsError ? " (couldn't be read)" : "");
	// this process's: registered by it, without a name (TDH doesn't know it)
	auto own = find(state, guid);
	CHECK(own != nullptr);
	if (own) {
		CHECK(std::ranges::find(own->Pids, pid) != own->Pids.end());
		CHECK(own->Name.empty() && own->Source == EtwProviderSource::None);
		CHECK(own->Sessions.empty());
	}
	// a manifest provider TDH knows, by name
	CHECK(std::ranges::any_of(state.Providers, [](auto& p) { return p.Name == L"Microsoft-Windows-Kernel-Process" && p.Source == EtwProviderSource::Manifest; }));
	// named ones first, by name
	auto firstUnnamed = std::ranges::find_if(state.Providers, [](auto& p) { return p.Name.empty(); });
	CHECK(std::all_of(firstUnnamed, state.Providers.end(), [](auto& p) { return p.Name.empty(); }));

	// a session of this test's own enabling it
	struct {
		EVENT_TRACE_PROPERTIES Properties;
		WCHAR Name[256];
	} props{};
	props.Properties.Wnode.BufferSize = sizeof(props);
	props.Properties.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
	props.Properties.Wnode.ClientContext = 1;
	props.Properties.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
	props.Properties.LoggerNameOffset = offsetof(decltype(props), Name);
	auto name = L"WinSysLive Test " + std::to_wstring(pid);
	TRACEHANDLE session = 0;
	auto error = ::StartTrace(&session, name.c_str(), &props.Properties);
	if (error != ERROR_SUCCESS) {
		printf("  no session of its own: %lu (not an administrator)\n", error);
		::EventUnregister(reg);
		return;
	}
	CHECK_EQ(::EnableTraceEx2(session, &guid, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_WARNING, 0x5, 0, 0, nullptr), (ULONG)ERROR_SUCCESS);
	state = EtwSessions::Read();
	own = find(state, guid);
	CHECK(own && own->Sessions.size() == 1);
	if (own && own->Sessions.size() == 1) {
		auto& s = own->Sessions[0];
		CHECK_EQ(s.Session, name);
		CHECK(s.Level == TRACE_LEVEL_WARNING && s.MatchAnyKeyword == 0x5);
		CHECK(std::ranges::find(s.Pids, pid) != s.Pids.end());
	}
	// the session's own list has it too
	auto mine = std::ranges::find(state.Sessions, name, &EtwSession::Name);
	CHECK(mine != state.Sessions.end() && std::ranges::any_of(mine->Providers, [&](auto& p) { return p.Id == guid; }));
	CHECK(EtwSessions::Stop(name));
	::EventUnregister(reg);
}
