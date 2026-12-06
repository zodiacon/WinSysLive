#include "pch.h"
#include "SheetThread.h"
#include <WTLHelper.h>
#include <thread>
#include <mutex>

namespace {
	// the sheets' threads, so the app can close them before it exits
	struct SheetThreadInfo {
		std::thread Thread;
		std::shared_ptr<std::atomic<DWORD>> ThreadId;	// 0 once the thread is done
		std::shared_ptr<std::atomic<HWND>> Window;		// the sheet, while it's open
	};
	std::mutex s_Lock;
	std::vector<SheetThreadInfo> s_Threads;
	std::atomic<bool> s_Closing;
}

void SheetThread::Start(std::function<void(std::atomic<HWND>& window)> body) {
	std::lock_guard lock(s_Lock);
	if (s_Closing)
		return;
	// the threads of sheets already closed
	std::erase_if(s_Threads, [](auto& t) {
		if (*t.ThreadId)
			return false;
		t.Thread.join();
		return true;
		});

	auto id = std::make_shared<std::atomic<DWORD>>(0);
	auto window = std::make_shared<std::atomic<HWND>>(nullptr);
	std::thread thread([body = std::move(body), id, window]() {
		// a UI thread: at the class's normal, not two below as the workers start (ThreadPriority)
		::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_NORMAL);
		{
			// a message queue, before CloseAll can post to it
			MSG msg;
			::PeekMessage(&msg, nullptr, 0, 0, PM_NOREMOVE);
			*id = ::GetCurrentThreadId();
			// the sheet's windows themed as the main thread's are
			WTLHelper::InitThread();
			// the Modules page's file properties are the shell's (SHObjectProperties)
			auto com = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
			body(*window);
			if (SUCCEEDED(com))
				::CoUninitialize();
		}
		WTLHelper::TermThread();
		*id = 0;
		});
	// the thread sets its ID once it has a message queue
	while (*id == 0 && ::WaitForSingleObject(thread.native_handle(), 0) == WAIT_TIMEOUT)
		::Sleep(1);
	s_Threads.push_back({ std::move(thread), id, window });
}

bool SheetThread::IsClosing() {
	return s_Closing;
}

void SheetThread::SetTopmost(bool topmost) {
	std::lock_guard lock(s_Lock);
	for (auto& t : s_Threads) {
		HWND hWnd = *t.Window;
		DWORD tid = *t.ThreadId;
		if (hWnd && tid && ::GetWindowThreadProcessId(hWnd, nullptr) == tid)
			// asynchronous: the sheet's thread may be busy in a page's query
			::SetWindowPos(hWnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
				SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
	}
}

void SheetThread::CloseAll() {
	std::vector<SheetThreadInfo> threads;
	{
		std::lock_guard lock(s_Lock);
		s_Closing = true;
		threads = std::move(s_Threads);
	}
	for (auto& t : threads)
		if (DWORD tid = *t.ThreadId)
			::PostThreadMessage(tid, WM_QUIT, 0, 0);
	// a sheet stuck in a page's query isn't waited for long: the process is exiting anyway. One by one, as
	// WaitForMultipleObjects takes at most 64 handles
	auto deadline = ::GetTickCount64() + 3000;
	for (auto& t : threads) {
		auto now = ::GetTickCount64();
		if (::WaitForSingleObject(t.Thread.native_handle(), now < deadline ? DWORD(deadline - now) : 0) == WAIT_OBJECT_0)
			t.Thread.join();
		else
			t.Thread.detach();
	}
}

void SheetThread::CloseOwnedDialogs(HWND sheet) {
	// they can ask what they need to (a memory region's protection to restore)
	struct Owned {
		HWND Sheet;
		std::vector<HWND> Windows;
	} owned{ sheet };
	::EnumThreadWindows(::GetCurrentThreadId(), [](HWND hWnd, LPARAM param) {
		// dialogs only: the sheet owns its controls' tooltips too
		auto& owned = *reinterpret_cast<Owned*>(param);
		WCHAR name[16];
		if (::GetWindow(hWnd, GW_OWNER) == owned.Sheet && ::GetClassName(hWnd, name, _countof(name))
			&& ::wcscmp(name, L"#32770") == 0)
			owned.Windows.push_back(hWnd);
		return TRUE;
		}, (LPARAM)&owned);
	for (auto hWnd : owned.Windows)
		if (::IsWindow(hWnd))
			::SendMessage(hWnd, WM_CLOSE, 0, 0);
}
