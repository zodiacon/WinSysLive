#include "pch.h"
#include "resource.h"
#include "Interfaces.h"
#include "WslLowerPane.h"

using namespace WinSys;

CWslLowerPane::CWslLowerPane() {
	m_bTabCloseButton = false;
	m_bDestroyImageList = false;	// the frame's
}

void CWslLowerPane::Init(IMainFrame* frame, std::function<void()> pageChanged) {
	m_Frame = frame;
	m_PageChanged = std::move(pageChanged);
	SetImageList(frame->GetImageList());
	m_Files.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Modules.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Threads.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	AddPage(m_Files, L"File Descriptors", frame->GetIconIndex(IDI_HANDLES));
	AddPage(m_Modules, L"Modules", frame->GetIconIndex(IDI_MODULES));
	AddPage(m_Threads, L"Threads", frame->GetIconIndex(IDI_THREADS));
	SetActivePage(FilesPage);
}

void CWslLowerPane::ClearPages(WslPageStatus status) {
	m_Files.Clear(status);
	m_Modules.Clear(status);
	m_Threads.Clear(status);
}

void CWslLowerPane::SetProcess(std::optional<Target> target) {
	if (target == m_Target)
		return;
	m_Target = std::move(target);
	ClearPages(m_Target ? WslPageStatus::Waiting : WslPageStatus::NoProcess);
}

WslDetailKind CWslLowerPane::GetWantedKinds() const {
	if (!m_Target)
		return WslDetailKind::None;
	// the threads with any page: a few lines, and the main thread's start tells a reused PID
	auto kinds = WslDetailKind::Threads;
	switch (GetActivePage()) {
		case FilesPage: kinds |= WslDetailKind::Files; break;
		case ModulesPage: kinds |= WslDetailKind::Maps; break;
	}
	return kinds;
}

void CWslLowerPane::Update(WslFrame const& frame, WslSystem const& system) {
	if (!m_Target || !frame.Details || frame.Details->Pid != m_Target->Pid)
		return;
	auto& details = *frame.Details;
	// the PID taken by another process since: the selected one is gone
	auto main = std::ranges::find(details.Threads, details.Pid, &WslThread::Tid);
	if (main != details.Threads.end() && main->StartTicks != m_Target->StartTicks) {
		ClearPages(WslPageStatus::Gone);
		return;
	}
	if ((details.Kinds & WslDetailKind::Threads) != WslDetailKind::None)
		m_Threads.Update(details, frame.CpuTotalTicks, system.ClockTicks, frame.UptimeSeconds, frame.ReadTime);
	if ((details.Kinds & WslDetailKind::Files) != WslDetailKind::None)
		m_Files.Update(details);
	if ((details.Kinds & WslDetailKind::Maps) != WslDetailKind::None)
		m_Modules.Update(details);
}

void CWslLowerPane::SetListFont(HFONT font) {
	// the tabs too (their height, and the pages' layout, follow the font)
	SetFont(font);
	m_Files.SetListFont(font);
	m_Modules.SetListFont(font);
	m_Threads.SetListFont(font);
}

void CWslLowerPane::ResetImageList() {
	SetImageList(m_Frame->GetImageList());
}

void CWslLowerPane::SaveColumns() const {
	m_Files.SaveColumns();
	m_Modules.SaveColumns();
	m_Threads.SaveColumns();
}

bool CWslLowerPane::HasFocus() const {
	auto focus = ::GetFocus();
	return focus && (focus == m_hWnd || IsChild(focus));
}

bool CWslLowerPane::CanCopy() const {
	switch (GetActivePage()) {
		case FilesPage: return m_Files.CanCopy();
		case ModulesPage: return m_Modules.CanCopy();
		case ThreadsPage: return m_Threads.CanCopy();
	}
	return false;
}

void CWslLowerPane::Copy() {
	switch (GetActivePage()) {
		case FilesPage: m_Files.Copy(); break;
		case ModulesPage: m_Modules.Copy(); break;
		case ThreadsPage: m_Threads.Copy(); break;
	}
}

void CWslLowerPane::FocusFilter() {
	switch (GetActivePage()) {
		case FilesPage: m_Files.FocusFilter(); break;
		case ModulesPage: m_Modules.FocusFilter(); break;
		case ThreadsPage: m_Threads.FocusFilter(); break;
	}
}

void CWslLowerPane::OnPageActivated(int page) {
	CNativeCustomTabViewImpl<CWslLowerPane>::OnPageActivated(page);
	if (m_PageChanged && m_Target)
		m_PageChanged();
}
