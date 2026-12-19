#pragma once

#include <memory>
#include <WinSys/Wsl.h>
#include "WslDistroHistory.h"

//
// What a distribution's property sheet starts with, copied from the WSL tab on the UI thread
//
struct WslDistroProperties {
	WinSys::WslDistro Distro;
	bool Running{ false };
	// the WSL tab's last frame's numbers for a running one (0: none)
	int Processes{ 0 };
	uint32_t Threads{ 0 };
	// the WSL view, which a page's Go to Process posts WM_WSL_GOTO_PROCESS to
	HWND View{ nullptr };
	// the WSL tab's samples of it (none if it hasn't run since the tab opened), and their interval
	std::shared_ptr<WslDistroHistory> History;
	int UpdateInterval{ 1000 };
};

// wParam: the PID; lParam: a new std::wstring with the distribution's name, the receiver's to delete
constexpr UINT WM_WSL_GOTO_PROCESS = WM_APP + 0x1E5;
