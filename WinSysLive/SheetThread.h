#pragma once

#include <functional>
#include <atomic>
#include "AppSettings.h"

//
// The property sheets' threads (a Windows process's, CProcessSheet; a Linux process's, CWslProcessSheet): each sheet
// runs on a UI thread of its own, so a slow page doesn't hold up the main window and the main window's refreshes don't
// hold up the sheet. The threads are kept so the app can make the sheets topmost with the main window and close them
// before it exits.
//
namespace SheetThread {
	// runs body on a new thread, with a message queue, WTLHelper's theming hook and COM (apartment); body creates its
	// sheet and runs it (Run), setting window while the sheet is up
	void Start(std::function<void(std::atomic<HWND>& window)> body);
	// the app is closing the sheets: a sheet not yet created isn't
	[[nodiscard]] bool IsClosing();
	// makes the open sheets topmost or not, as the main window (Always on Top); a sheet opened later reads the setting
	void SetTopmost(bool topmost);
	// closes the open sheets and waits (a while) for their threads, before the app exits: a sheet left open while the
	// app shut down lost its window under its message loop
	void CloseAll();

	// after the sheet's windows were closed by the user: its modeless dialogs close as if their Close were clicked
	void CloseOwnedDialogs(HWND sheet);

	// creates the modeless sheet and runs its message loop until it's closed (Close, Escape, the close box) or the app
	// quits (WM_QUIT)
	template<typename TSheet>
	void Run(TSheet& sheet, std::atomic<HWND>& window) {
		if (IsClosing() || !sheet.Create(nullptr))
			return;
		// the sheet has no owner, so it's topmost as the main window is (Always on Top), or the main window covers it.
		// Known before the setting is read, so a change in between reaches it either way
		window = sheet.m_hWnd;
		if (AppSettings::Get().AlwaysOnTop())
			sheet.SetWindowPos(HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		sheet.ShowWindow(SW_SHOW);
		bool quit = true;
		MSG msg;
		while (::GetMessage(&msg, nullptr, 0, 0)) {
			// the sheet's modeless dialogs (the Memory page's regions) get their keys too (Tab, Escape)
			auto root = msg.hwnd ? ::GetAncestor(msg.hwnd, GA_ROOT) : nullptr;
			bool owned = root && root != sheet.m_hWnd && ::GetWindow(root, GW_OWNER) == sheet.m_hWnd;
			if (owned ? !::IsDialogMessage(root, &msg) : !sheet.IsDialogMessage(&msg)) {
				::TranslateMessage(&msg);
				::DispatchMessage(&msg);
			}
			// a modeless sheet stays open until its active page is gone
			if (!sheet.IsWindow() || !sheet.GetActivePage()) {
				quit = false;
				break;
			}
		}
		// not when the app is exiting (WM_QUIT): CloseAll waits only briefly for the thread, so the dialogs are just
		// destroyed with the sheet (a region's protection is then restored without asking)
		if (!quit && sheet.IsWindow())
			CloseOwnedDialogs(sheet.m_hWnd);
		window = nullptr;
		if (sheet.IsWindow())
			sheet.DestroyWindow();
	}
}
