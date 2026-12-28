#include "pch.h"
#include "TestFramework.h"
#include <WinSys/ProcessWindows.h>
#include <functional>
#include <future>
#include <thread>

using namespace WinSys;

// the actions on windows (ProcessWindows), on windows of this process on a thread of their own, as the actions are
// carried out by the window's thread

namespace {
	// a top-level window with a child, whose thread takes messages until the end of the test
	struct TestWindow {
		HWND Window{ nullptr }, Child{ nullptr };

		TestWindow() {
			std::promise<void> ready;
			m_Thread = std::thread([&] {
				Window = ::CreateWindowEx(0, L"Static", L"WinSysLive test", WS_OVERLAPPEDWINDOW, 100, 100, 400, 300,
					nullptr, nullptr, nullptr, nullptr);
				Child = ::CreateWindowEx(0, L"Static", L"child", WS_CHILD | WS_VISIBLE, 10, 20, 50, 30, Window, nullptr, nullptr, nullptr);
				ready.set_value();
				MSG msg;
				while (::GetMessage(&msg, nullptr, 0, 0) > 0)
					::DispatchMessage(&msg);
				::DestroyWindow(Window);
			});
			ready.get_future().wait();
		}
		~TestWindow() {
			::PostThreadMessage(::GetThreadId(m_Thread.native_handle()), WM_QUIT, 0, 0);
			m_Thread.join();
		}

	private:
		std::thread m_Thread;
	};

	// the actions are asynchronous
	bool Becomes(std::function<bool()> const& condition) {
		for (int i = 0; i < 100; i++) {
			if (condition())
				return true;
			::Sleep(20);
		}
		return false;
	}

	bool HasBounds(HWND hWnd, RECT const& expected) {
		auto bounds = ProcessWindows::GetBounds(hWnd);
		return bounds && ::EqualRect(&*bounds, &expected);
	}
}

TEST(Windows_LiveStates) {
	TestWindow w;
	CHECK(w.Window && w.Child);
	CHECK(ProcessWindows::Show(w.Window, true));
	CHECK(Becomes([&] { return ::IsWindowVisible(w.Window); }));
	CHECK(ProcessWindows::Minimize(w.Window));
	CHECK(Becomes([&] { return ::IsIconic(w.Window); }));
	CHECK(ProcessWindows::Restore(w.Window));
	CHECK(Becomes([&] { return !::IsIconic(w.Window); }));
	CHECK(ProcessWindows::Maximize(w.Window));
	CHECK(Becomes([&] { return ::IsZoomed(w.Window); }));
	CHECK(ProcessWindows::Restore(w.Window));
	CHECK(Becomes([&] { return !::IsZoomed(w.Window); }));
	CHECK(ProcessWindows::Show(w.Window, false));
	CHECK(Becomes([&] { return !::IsWindowVisible(w.Window); }));
}

TEST(Windows_LiveZOrder) {
	TestWindow w;
	// shown first: Windows ignores the first request to make a process's first window topmost if it was never shown
	CHECK(ProcessWindows::Show(w.Window, true));
	CHECK(Becomes([&] { return ::IsWindowVisible(w.Window); }));
	auto topmost = [&] { return (::GetWindowLongPtr(w.Window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
	CHECK(ProcessWindows::SetTopmost(w.Window, true));
	CHECK(Becomes(topmost));
	CHECK(ProcessWindows::SetTopmost(w.Window, false));
	CHECK(Becomes([&] { return !topmost(); }));
	// sent to the back, a topmost window isn't one any more
	CHECK(ProcessWindows::SetTopmost(w.Window, true));
	CHECK(Becomes(topmost));
	CHECK(ProcessWindows::SendToBack(w.Window));
	CHECK(Becomes([&] { return !topmost(); }));
}

TEST(Windows_LiveBounds) {
	TestWindow w;
	RECT bounds{ 150, 160, 650, 560 };
	CHECK(ProcessWindows::SetBounds(w.Window, bounds));
	CHECK(Becomes([&] { return HasBounds(w.Window, bounds); }));
	// a child window's are in its parent's client area
	CHECK(HasBounds(w.Child, { 10, 20, 60, 50 }));
	RECT child{ -5, 7, 95, 47 };
	CHECK(ProcessWindows::SetBounds(w.Child, child));
	CHECK(Becomes([&] { return HasBounds(w.Child, child); }));
	// minimized or maximized: the rectangle it's restored to, and it's restored to be moved
	for (auto change : { ProcessWindows::Minimize, ProcessWindows::Maximize }) {
		CHECK(change(w.Window));
		CHECK(Becomes([&] { return ::IsIconic(w.Window) || ::IsZoomed(w.Window); }));
		CHECK(HasBounds(w.Window, bounds));
		::OffsetRect(&bounds, 10, 20);
		CHECK(ProcessWindows::SetBounds(w.Window, bounds));
		CHECK(Becomes([&] { return !::IsIconic(w.Window) && !::IsZoomed(w.Window) && HasBounds(w.Window, bounds); }));
	}
}

TEST(Windows_LiveGone) {
	HWND gone;
	{
		TestWindow w;
		gone = w.Window;
	}
	CHECK(!ProcessWindows::GetBounds(gone));
	for (auto action : { ProcessWindows::Minimize, ProcessWindows::Maximize, ProcessWindows::Restore, ProcessWindows::SendToBack }) {
		::SetLastError(0);
		CHECK(!action(gone));
		CHECK_EQ((int)::GetLastError(), ERROR_INVALID_WINDOW_HANDLE);
	}
	CHECK(!ProcessWindows::SetBounds(gone, { 0, 0, 10, 10 }));
	CHECK(!ProcessWindows::Show(gone, true));
}
