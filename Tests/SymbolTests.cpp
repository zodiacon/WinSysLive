#include "pch.h"
#include "TestFramework.h"
#include <WinSys/SymbolHandler.h>

using namespace WinSys;

// what a stack walk reads from the copy of a stack: only what's wholly inside it
TEST(StackCopy_Read) {
	StackCopy copy{ 0x1000, { 1, 2, 3, 4, 5, 6, 7, 8 } };
	uint8_t buffer[8]{};
	CHECK(copy.Read(0x1000, buffer, 8));
	CHECK(buffer[0] == 1 && buffer[7] == 8);
	CHECK(copy.Read(0x1006, buffer, 2));
	CHECK(buffer[0] == 7 && buffer[1] == 8);
	CHECK(!copy.Read(0xFFF, buffer, 2));
	CHECK(!copy.Read(0x1007, buffer, 2));
	CHECK(!copy.Read(0x1008, buffer, 1));
	CHECK(!copy.Read(0x1000, buffer, 9));
	CHECK(!copy.Read(0x5000, buffer, 1));
}

// an address so high that the range's end wraps around to a small one (a junk return address's call instruction, looked
// for before it: this crashed the app on asus_framework.exe's 32-bit threads)
TEST(StackCopy_ReadWrapsAround) {
	StackCopy copy{ 0x1000, { 1, 2, 3, 4, 5, 6, 7, 8 } };
	uint8_t buffer[8]{};
	CHECK(!copy.Read(~0ull, buffer, 2));
	CHECK(!copy.Read(~0ull - 1, buffer, 2));
	CHECK(!copy.Read(~0ull - 7, buffer, 8));
	CHECK(!copy.Read(0x1004, buffer, ~(size_t)0));
}

// a 32-bit process's threads: native frames, then 32-bit ones
TEST(StackCapture_Wow64Live) {
	WCHAR dir[MAX_PATH];
	if (!::GetSystemWow64Directory(dir, _countof(dir)))
		return;
	auto cmd = std::wstring(dir) + L"\\cmd.exe";
	std::wstring line = L"\"" + cmd + L"\" /c ping -n 30 127.0.0.1 >nul";
	STARTUPINFO si{ sizeof(si) };
	wil::unique_process_information pi;
	CHECK(::CreateProcess(cmd.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi));
	if (!pi.hProcess)
		return;
	::Sleep(1000);
	SymbolHandler::SetOptions();
	{
		auto handler = SymbolHandler::ForProcess(pi.dwProcessId, 0, L"");
		CHECK(handler != nullptr);
		std::vector<StackFrameAddress> frames;
		CHECK(handler && handler->CaptureStack(pi.dwThreadId, frames));
		CHECK(std::ranges::any_of(frames, [](auto& f) { return !f.Is32Bit; }));
		CHECK(std::ranges::any_of(frames, [](auto& f) { return f.Is32Bit; }));
	}
	::TerminateProcess(pi.hProcess, 0);
}
