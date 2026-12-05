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
	m_Threads.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	AddPage(m_Threads, L"Threads", frame->GetIconIndex(IDI_THREADS));
	SetActivePage(ThreadsPage);
}

void CWslLowerPane::SetProcess(std::optional<Target> target) {
	if (target == m_Target)
		return;
	m_Target = std::move(target);
	m_Threads.Clear(m_Target ? CWslThreadsPage::Status::Waiting : CWslThreadsPage::Status::NoProcess);
}

WslDetailKind CWslLowerPane::GetWantedKinds() const {
	if (!m_Target)
		return WslDetailKind::None;
	switch (GetActivePage()) {
		case ThreadsPage: return WslDetailKind::Threads;
	}
	return WslDetailKind::None;
}

void CWslLowerPane::Update(WslFrame const& frame, WslSystem const& system) {
	if (!m_Target || !frame.Details || frame.Details->Pid != m_Target->Pid)
		return;
	auto& details = *frame.Details;
	if ((details.Kinds & WslDetailKind::Threads) != WslDetailKind::None) {
		// the PID taken by another process since: the selected one is gone
		auto main = std::ranges::find(details.Threads, details.Pid, &WslThread::Tid);
		if (main != details.Threads.end() && main->StartTicks != m_Target->StartTicks)
			m_Threads.Clear(CWslThreadsPage::Status::Gone);
		else
			m_Threads.Update(details, frame.CpuTotalTicks, system.ClockTicks, frame.UptimeSeconds, frame.ReadTime);
	}
}

void CWslLowerPane::SetListFont(HFONT font) {
	// the tabs too (their height, and the pages' layout, follow the font)
	SetFont(font);
	m_Threads.SetListFont(font);
}

void CWslLowerPane::ResetImageList() {
	SetImageList(m_Frame->GetImageList());
}

void CWslLowerPane::SaveColumns() const {
	m_Threads.SaveColumns();
}

bool CWslLowerPane::HasFocus() const {
	auto focus = ::GetFocus();
	return focus && (focus == m_hWnd || IsChild(focus));
}

bool CWslLowerPane::CanCopy() const {
	switch (GetActivePage()) {
		case ThreadsPage: return m_Threads.CanCopy();
	}
	return false;
}

void CWslLowerPane::Copy() {
	switch (GetActivePage()) {
		case ThreadsPage: m_Threads.Copy(); break;
	}
}

void CWslLowerPane::FocusFilter() {
	switch (GetActivePage()) {
		case ThreadsPage: m_Threads.FocusFilter(); break;
	}
}

void CWslLowerPane::OnPageActivated(int page) {
	CNativeCustomTabViewImpl<CWslLowerPane>::OnPageActivated(page);
	if (m_PageChanged && m_Target)
		m_PageChanged();
}
