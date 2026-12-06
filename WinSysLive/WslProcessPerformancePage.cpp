#include "pch.h"
#include "WslProcessPerformancePage.h"
#include "PerfPages.h"
#include "FormatHelper.h"
#include <WTLHelper.h>

CWslProcessPerformancePage::CWslProcessPerformancePage(int updateInterval) : m_Interval(updateInterval) {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"Performance";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_PERFORMANCE);
}

void CWslProcessPerformancePage::Push(WslProcessSample const& sample) {
	m_Samples.push_back(sample);
	if (m_Samples.size() > Capacity)
		m_Samples.pop_front();
	if (m_Cpu.IsWindow()) {
		Show(sample);
		ShowText();
	}
}

void CWslProcessPerformancePage::SetExited() {
	m_Exited = true;
	if (m_Text.IsWindow())
		ShowText();
}

void CWslProcessPerformancePage::Show(WslProcessSample const& s) {
	float cpu[] = { s.Cpu, s.Kernel };
	m_Cpu.PushSamples(cpu, 2);
	float memory[] = { (float)s.Resident, (float)s.Private };
	m_Memory.PushSamples(memory, 2);
	float size = (float)s.Virtual, threads = (float)s.Threads;
	m_Virtual.PushSamples(&size, 1);
	m_Threads.PushSamples(&threads, 1);
}

void CWslProcessPerformancePage::ShowText() {
	if (m_Samples.empty()) {
		m_Text.SetWindowText(m_Exited ? L"The process has exited." : L"Waiting for the next frame...");
		return;
	}
	auto& s = m_Samples.back();
	m_Text.SetWindowText(std::format(L"{}CPU: {:.2f}% (kernel {:.2f}%)    Resident: {}    Private: {}    Virtual: {}    Threads: {}",
		m_Exited ? L"Exited; last: " : L"", s.Cpu, s.Kernel, FormatHelper::FormatBytes(s.Resident), FormatHelper::FormatBytes(s.Private),
		FormatHelper::FormatBytes(s.Virtual), s.Threads).c_str());
}

LRESULT CWslProcessPerformancePage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	using namespace GraphCtrl;
	auto style = GCS_GRID | GCS_SCROLLGRID | GCS_FILL | GCS_AXISLABELS | GCS_LEGEND | GCS_TOOLTIP;
	m_Cpu.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Cpu.AddSeries(L"Total", SeriesStyle{ PerfColors::User, PerfColors::User });
	m_Cpu.AddSeries(L"Kernel", SeriesStyle{ PerfColors::Kernel, PerfColors::Kernel });
	m_Cpu.SetTitle(L"CPU (of the VM's processors)");
	m_Cpu.SetRange(0, 100);
	m_Cpu.SetValueFormatter(Format::Percent);

	m_Memory.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Memory.AddSeries(L"Resident", SeriesStyle{ PerfColors::Memory, PerfColors::Memory });
	m_Memory.AddSeries(L"Private", SeriesStyle{ PerfColors::GpuShared, PerfColors::GpuShared });
	m_Memory.SetTitle(L"Memory");
	m_Memory.SetRange(0, 1 << 20);
	m_Memory.SetAutoScale(true);
	m_Memory.SetValueFormatter(Format::Bytes);

	m_Virtual.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Virtual.AddSeries(L"Virtual", SeriesStyle{ PerfColors::DiskActive, PerfColors::DiskActive });
	m_Virtual.SetTitle(L"Virtual Size");
	m_Virtual.SetRange(0, 1 << 20);
	m_Virtual.SetAutoScale(true);
	m_Virtual.SetValueFormatter(Format::Bytes);

	m_Threads.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Threads.AddSeries(L"Threads", SeriesStyle{ PerfColors::Send, PerfColors::Send });
	m_Threads.SetTitle(L"Threads");
	m_Threads.SetRange(0, 10);
	m_Threads.SetAutoScale(true);
	m_Threads.SetValueFormatter(Format::Number);

	m_Text.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS, 0, IdText);
	m_Text.SetFont(GetFont());

	auto theme = WTLHelper::IsDarkMode() ? GraphTheme::Dark() : GraphTheme::Light();
	auto seconds = (int)Capacity * m_Interval / 1000;
	auto span = seconds % 60 == 0 ? std::format(L"{} minutes", seconds / 60) : std::format(L"{} seconds", seconds);
	for (auto graph : { &m_Cpu, &m_Memory, &m_Virtual, &m_Threads }) {
		graph->SetHistoryLength(Capacity);
		graph->SetTheme(theme);
		graph->SetTimeSpanText(span);
	}
	// the samples so far, then the expected interval: a burst of pushes isn't missed intervals
	for (auto& s : m_Samples)
		Show(s);
	for (auto graph : { &m_Cpu, &m_Memory, &m_Virtual, &m_Threads })
		graph->SetExpectedInterval(m_Interval);
	ShowText();

	CRect rc;
	GetClientRect(&rc);
	Layout(rc.Width(), rc.Height());
	return TRUE;
}

LRESULT CWslProcessPerformancePage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	Layout(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
	return 0;
}

void CWslProcessPerformancePage::Layout(int cx, int cy) {
	if (!m_Cpu.IsWindow())
		return;
	CRect units(0, 0, 7, 11);
	MapDialogRect(&units);
	int margin = units.right, lineHeight = units.bottom, gap = units.right / 2;
	m_Text.MoveWindow(margin, cy - margin - lineHeight, (std::max)(0, cx - 2 * margin), lineHeight);
	CRect area(margin, margin, cx - margin, cy - margin - lineHeight - gap);
	GraphCtrl::CGraphControl* graphs[] = { &m_Cpu, &m_Memory, &m_Virtual, &m_Threads };
	// two columns when there's room, as the distribution's sheet's
	int columns = area.Width() >= ::MulDiv(560, ::GetDpiForWindow(m_hWnd), 96) ? 2 : 1;
	int rows = _countof(graphs) / columns;
	int width = (std::max)(0, area.Width() - (columns - 1) * gap), height = (std::max)(0, area.Height() - (rows - 1) * gap);
	for (int i = 0; i < _countof(graphs); i++) {
		int row = i / columns, column = i % columns;
		int x = area.left + column * (width / columns + gap), top = area.top + row * (height / rows + gap);
		int w = column == columns - 1 ? area.right - x : width / columns;
		int h = row == rows - 1 ? area.bottom - top : height / rows;
		graphs[i]->MoveWindow(x, top, (std::max)(0, w), (std::max)(0, h));
	}
}
