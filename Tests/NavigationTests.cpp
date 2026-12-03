#include "pch.h"
#include "TestFramework.h"
#include "..\WinSysLive\NavigationHistory.h"

//
// Details > Back and Forward's history (WinSysLive\NavigationHistory.h): Go to records where it came from, Back and
// Forward move between the lists as a browser's, a new Go to drops Forward, the current place is passed over, the limit
//

namespace {
	struct Place {
		int Tab;
		std::wstring Key;
		bool operator==(Place const&) const = default;
	};
	using History = NavigationHistory<Place>;
}

TEST(Navigation_BackForward) {
	History h;
	CHECK(!h.CanGoBack() && !h.CanGoForward());
	CHECK(!h.Back({ 0, L"" }));

	// Processes (PID 100) -> Go to Kernel Module -> Go to Driver
	Place processes{ 0, L"100" }, modules{ 1, L"x.sys" }, drivers{ 2, L"xsvc" };
	h.Jumped(processes);
	h.Jumped(modules);
	CHECK(h.CanGoBack() && !h.CanGoForward());

	auto back = h.Back(drivers);
	CHECK(back && *back == modules);
	CHECK(h.CanGoForward());
	back = h.Back(modules);
	CHECK(back && *back == processes);
	CHECK(!h.CanGoBack());
	CHECK(!h.Back(processes));

	auto forward = h.Forward(processes);
	CHECK(forward && *forward == modules);
	forward = h.Forward(modules);
	CHECK(forward && *forward == drivers);
	CHECK(!h.CanGoForward());
	// and back again the same way
	back = h.Back(drivers);
	CHECK(back && *back == modules);
}

TEST(Navigation_JumpDropsForward) {
	History h;
	h.Jumped({ 0, L"1" });
	h.Jumped({ 1, L"a" });
	auto back = h.Back({ 2, L"b" });
	CHECK(back && back->Tab == 1);
	CHECK(h.CanGoForward());
	// a Go to from here: what was ahead is gone
	h.Jumped({ 1, L"a" });
	CHECK(!h.CanGoForward());
	// the same place twice in a row is kept once
	CHECK_EQ(h.GetBackCount(), size_t(2));
}

TEST(Navigation_SkipsCurrent) {
	History h;
	h.Jumped({ 0, L"1" });
	h.Jumped({ 1, L"a" });
	// the user went back to { 1, "a" } on their own (the tab, the same selection): Back goes past it
	auto back = h.Back({ 1, L"a" });
	CHECK(back && *back == (Place{ 0, L"1" }));
	auto forward = h.Forward(*back);
	CHECK(forward && *forward == (Place{ 1, L"a" }));
	// nothing but the current place: nothing to go back to
	History one;
	one.Jumped({ 3, L"" });
	CHECK(!one.Back({ 3, L"" }));
	CHECK(!one.CanGoBack());
}

TEST(Navigation_Limit) {
	History h;
	for (int i = 0; i < 70; i++)
		h.Jumped({ i, L"" });
	CHECK_EQ(h.GetBackCount(), History::Max);
	int last = -1;
	Place current{ 100, L"" };
	while (auto back = h.Back(current)) {
		last = back->Tab;
		current = *back;
	}
	CHECK_EQ(last, 70 - (int)History::Max);
}
