#include "pch.h"
#include "resource.h"
#include <ListViewhelper.h>
#include <DpiHelper.h>
#include "WslView.h"
#include "WslProcessSheet.h"
#include "WslReniceDlg.h"
#include "WslDistroSheet.h"
#include "WslFindDlg.h"
#include "WslPortsDlg.h"
#include "FormatHelper.h"
#include "Highlight.h"
#include "AppSettings.h"
#include <WinSys/Helpers.h>
#include <ClipboardHelper.h>
#include <ToolbarHelper.h>
#include <WTLHelper.h>
#include <unordered_set>

using namespace WinSys;

namespace {
	// in CWslView::Column order; the keys are stored in the WslColumns setting (widths at 96 DPI)
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Distribution / Process", L"Name", 240, LVCFMT_LEFT, true, true },
		{ L"PID", L"Pid", 70, LVCFMT_RIGHT, true },
		{ L"Parent PID", L"ParentPid", 75, LVCFMT_RIGHT, false },
		{ L"User", L"User", 100, LVCFMT_LEFT, true },
		{ L"State", L"State", 90, LVCFMT_LEFT, true },
		{ L"CPU (%)", L"Cpu", 65, LVCFMT_RIGHT, true },
		{ L"CPU Time", L"CpuTime", 90, LVCFMT_RIGHT, true },
		{ L"Threads", L"Threads", 60, LVCFMT_RIGHT, true },
		{ L"Memory", L"Resident", 90, LVCFMT_RIGHT, true },
		// from /proc/<pid>/status: anonymous resident memory (private), file-backed and shared memory, swapped out
		{ L"Private", L"Private", 90, LVCFMT_RIGHT, true, false, nullptr, 1 },
		{ L"Shared", L"Shared", 90, LVCFMT_RIGHT, false },
		{ L"Swap", L"Swap", 80, LVCFMT_RIGHT, false },
		{ L"Virtual Size", L"Virtual", 100, LVCFMT_RIGHT, false },
		{ L"Start Time", L"StartTime", 150, LVCFMT_LEFT, true },
		{ L"Command Line", L"CommandLine", 400, LVCFMT_LEFT, true },
		{ L"Processes", L"Processes", 75, LVCFMT_RIGHT, false },
		{ L"Executable", L"Executable", 250, LVCFMT_LEFT, false },
		{ L"Current Directory", L"Cwd", 200, LVCFMT_LEFT, false },
		{ L"Process Group", L"ProcessGroup", 85, LVCFMT_RIGHT, false },
		{ L"Session", L"Session", 70, LVCFMT_RIGHT, false },
		{ L"Terminal", L"Terminal", 70, LVCFMT_LEFT, false },
		{ L"Control Group", L"Cgroup", 250, LVCFMT_LEFT, false },
		{ L"PID Namespace", L"PidNamespace", 115, LVCFMT_RIGHT, false },
		// from /proc/<pid>/smaps_rollup, read only while one of them is shown (WantsRollup): proportional set size,
		// unique set size, dirty pages
		{ L"PSS", L"Pss", 90, LVCFMT_RIGHT, false },
		{ L"USS", L"Uss", 90, LVCFMT_RIGHT, false },
		{ L"Dirty", L"Dirty", 90, LVCFMT_RIGHT, false },
	};

	const auto PollInterval = std::chrono::seconds(5);

	// the toolbar right of the filter box
	const ToolBarButtonInfo s_BarButtons[] = {
		{ ID_WSL_SHOWTHREADS, IDI_THREADS, BTNS_CHECK | BTNS_AUTOSIZE, L"Show Threads" },
		{ ID_WSL_FINDFILES, IDI_FILE, BTNS_AUTOSIZE, L"Find Files" },
		{ ID_WSL_PORTS, IDI_PORT, BTNS_AUTOSIZE, L"Ports" },
	};
	const int BarImageSize = 16;	// at 96 DPI
}

CString CWslView::GetTitle() const {
	return L"WSL";
}

LRESULT CWslView::OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	static_assert(_countof(s_Columns) == (int)Column::_Count);

	CreateSimpleReBar(ATL_SIMPLE_REBAR_NOBORDER_STYLE);
	auto& settings = AppSettings::Get();
	m_hWndClient = m_Splitter.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	// the splitter forwards the tree's notifications (WM_NOTIFY) to this view
	m_Tree.Create(m_Splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Tree.GetListCtrl().ModifyStyle(0, LVS_SHAREIMAGELISTS);
	m_Tree.SetImageList(Frame()->GetImageList(), LVSIL_SMALL);
	m_Tree.SetCallbackMode(true);
	SuspendHookWhilePainting(m_Tree.GetListCtrl());
	ListViewHelper::EnableColumnDpiScaling(m_Tree.GetListCtrl());
	SetColumns(ColumnLayout::Parse(settings.WslColumns(), s_Columns));
	m_Pane.Create(m_Splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Pane.Init(Frame(), [this] { RequestDetails(); });
	m_Splitter.SetSplitterPanes(m_Tree, m_Pane);
	m_Splitter.SetSplitterPosPct(std::clamp(settings.WslSplitterPos(), 10, 90), false);
	m_LowerPane = settings.WslLowerPane() != 0;
	m_Splitter.SetSinglePaneMode(m_LowerPane ? SPLIT_PANE_NONE : SPLIT_PANE_TOP);
	m_Filter.Create(m_hWndToolBar, IDC_VIEW_FILTER, 360, L"Filter: process, PID, user, command line or distribution (Ctrl+F)",
		m_Tree.GetListCtrl(), [this](auto&) {
			ArrangeTree();
			UpdateStatus();
		});
	AddSimpleReBarBand(m_Filter.GetHwnd(), nullptr, FALSE, m_Filter.GetWidth());
	m_ShowThreads = settings.WslShowThreads() != 0;
	m_TreeMode = settings.WslTreeMode() != 0;
	m_Bar = ToolbarHelper::CreateAndInitToolBar(m_hWndToolBar, s_BarButtons, _countof(s_BarButtons), BarImageSize);
	m_BarFont.Apply(m_Bar);
	AddSimpleReBarBand(m_Bar, nullptr, FALSE);
	// two bands would get grippers; the filter keeps its width, the bar's band takes the rest of the row
	CReBarCtrl rebar(m_hWndToolBar);
	for (UINT i = 0; i < rebar.GetBandCount(); i++) {
		REBARBANDINFO band{ sizeof(band), RBBIM_STYLE | RBBIM_CHILD };
		rebar.GetBandInfo(i, &band);
		band.fStyle |= RBBS_NOGRIPPER;
		band.fMask = RBBIM_STYLE;
		if (band.hwndChild == m_Filter.GetHwnd()) {
			band.fMask |= RBBIM_CHILDSIZE;
			band.cxMinChild = m_Filter.GetWidth();
		}
		rebar.SetBandInfo(i, &band);
	}
	m_Bar.CheckButton(ID_WSL_SHOWTHREADS, m_ShowThreads);

	// which distributions run: wsl.exe takes about 0.1 s, so on a thread, every few seconds
	m_Poller = std::jthread([this, hWnd = m_hWnd](std::stop_token stop) {
		while (!stop.stop_requested()) {
			auto state = std::make_unique<RunningState>();
			state->Distros = WslDistros::Enum();
			state->Running = WslDistros::GetRunning();
			if (stop.stop_requested())
				break;
			if (::PostMessage(hWnd, WM_WSL_RUNNING, 0, reinterpret_cast<LPARAM>(state.get())))
				state.release();
			std::unique_lock lock(m_PollLock);
			m_PollWake.wait_for(lock, stop, PollInterval, [this] { return std::exchange(m_PollNow, false); });
		}
		});
	return 0;
}

LRESULT CWslView::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	SaveColumns();
	SaveLayout();
	m_Poller.request_stop();
	m_Poller.join();
	// an answer posted before the thread stopped
	MSG msg;
	static_assert(WM_WSL_ACTION == WM_WSL_RUNNING + 1);
	while (::PeekMessage(&msg, m_hWnd, WM_WSL_RUNNING, WM_WSL_ACTION, PM_REMOVE)) {
		// PeekMessage returns WM_QUIT whatever the filter, and the frame posts it before its views are destroyed: it
		// goes back, or the app's message loop never ends
		if (msg.message == WM_QUIT) {
			::PostQuitMessage((int)msg.wParam);
			break;
		}
		if (msg.message == WM_WSL_ACTION)
			delete reinterpret_cast<ActionResult*>(msg.lParam);
		else
			delete reinterpret_cast<RunningState*>(msg.lParam);
	}
	// the helpers' inputs close: they end, and their distributions may idle out
	m_Monitors.clear();
	bHandled = FALSE;
	return 0;
}

void CWslView::UpdateLayout(BOOL resizeBars) {
	CViewBase::UpdateLayout(resizeBars);
	if (m_Bar) {
		CReBarCtrl rebar(m_hWndToolBar);
		rebar.MaximizeBand(rebar.GetBandCount() - 1, FALSE);
	}
}

void CWslView::LayoutBar() {
	if (!m_Bar)
		return;
	ToolbarHelper::UpdateToolBarImages(m_Bar, s_BarButtons, _countof(s_BarButtons), BarImageSize);
	m_BarFont.Apply(m_Bar);
	// its band, as AddSimpleReBarBand set it, for the buttons' new size
	CReBarCtrl rebar(m_hWndToolBar);
	for (UINT i = 0; i < rebar.GetBandCount(); i++) {
		REBARBANDINFO band{ sizeof(band), RBBIM_CHILD };
		if (rebar.GetBandInfo(i, &band) && band.hwndChild == m_Bar) {
			SIZE size{};
			m_Bar.GetMaxSize(&size);
			band.fMask = RBBIM_CHILDSIZE | RBBIM_IDEALSIZE;
			band.cxMinChild = band.cxIdeal = size.cx;
			band.cyMinChild = size.cy;
			rebar.SetBandInfo(i, &band);
			break;
		}
	}
	UpdateLayout();
}

LRESULT CWslView::OnFindFiles(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	FindFiles({});
	return 0;
}

std::vector<std::wstring> CWslView::GetRunningDistros() const {
	std::vector<std::wstring> running;
	for (auto& [name, row] : m_Distros)
		if (row.Running)
			running.push_back(name);
	std::ranges::sort(running, [](auto& a, auto& b) { return ::_wcsicmp(a.c_str(), b.c_str()) < 0; });
	return running;
}

LRESULT CWslView::OnPorts(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// wslrelay.exe forwards localhost's ports to the VM
	std::unordered_set<uint32_t> relays;
	for (auto& p : Frame()->GetProcessManager().GetProcesses())
		if (::_wcsicmp(p->GetImageName().c_str(), L"wslrelay.exe") == 0)
			relays.insert(p->Id);
	CWslPortsDlg dlg(GetRunningDistros(), std::move(relays));
	if (dlg.DoModal(m_hWnd) == IDOK && dlg.GetTarget())
		Frame()->GoToLinuxProcess(dlg.GetTarget()->Distro, dlg.GetTarget()->Pid);
	return 0;
}

void CWslView::FindFiles(std::wstring const& selected) {
	CWslFindDlg dlg(GetRunningDistros(), m_FindText, selected);
	auto result = dlg.DoModal(m_hWnd);
	m_FindText = dlg.GetText();
	// through the frame, for Go Back
	if (result == IDOK && dlg.GetTarget())
		Frame()->GoToLinuxProcess(dlg.GetTarget()->Distro, dlg.GetTarget()->Pid);
}

LRESULT CWslView::OnGoToProcess(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<std::wstring> distro(reinterpret_cast<std::wstring*>(lParam));
	auto frame = Frame()->GetHwnd();
	if (::IsIconic(frame))
		::ShowWindow(frame, SW_RESTORE);
	::SetForegroundWindow(frame);
	Frame()->GoToLinuxProcess(*distro, (uint32_t)wParam);
	return 0;
}

bool CWslView::SelectProcess(std::wstring const& distro, uint32_t pid) {
	for (auto& [key, row] : m_Processes) {
		if (row.Distro != distro || row.Process.Pid != pid || row.Exited)
			continue;
		if (!row.Item && !m_Filter.GetText().empty())
			m_Filter.Clear();
		if (!row.Item)
			return false;
		m_Tree.SelectItem(row.Item);
		m_Tree.SetFocus();
		return true;
	}
	return false;
}

bool CWslView::ShowWslDistro(std::wstring const& name, std::wstring const& id) {
	WslWindowsProcess wanted{ name, id };
	for (auto& [distro, row] : m_Distros) {
		if (!wanted.Find({ row.Info }))
			continue;
		// a distribution's row is hidden only by a filter that none of its processes matches
		if (!row.Item && !m_Filter.GetText().empty())
			m_Filter.Clear();
		if (!row.Item)
			return false;
		m_Tree.SelectItem(row.Item);
		m_Tree.SetFocus();
		return true;
	}
	return false;
}

LRESULT CWslView::OnShowThreads(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_ShowThreads = !m_ShowThreads;
	m_Bar.CheckButton(ID_WSL_SHOWTHREADS, m_ShowThreads);
	auto& settings = AppSettings::Get();
	settings.WslShowThreads(m_ShowThreads);
	settings.Save();
	if (m_ShowThreads) {
		// a frame with them now, rather than after the request already made
		for (auto& [name, monitor] : m_Monitors)
			if (monitor.Helper->IsRunning() && monitor.Helper->GetSystem())
				Request(name, monitor);
	}
	else {
		m_Tree.BeginUpdate();
		RemoveThreads();
		m_Tree.EndUpdate();
	}
	UpdateStatus();
	return 0;
}

void CWslView::RemoveThreads() {
	for (auto& [key, row] : m_Threads)
		DeleteItem(row);
	m_Threads.clear();
	for (auto& [name, monitor] : m_Monitors)
		monitor.ThreadsLoaded = false;
}

void CWslView::OnActivate(bool active) {
	m_Active = active;
	Frame()->GetUI().UIEnable(ID_VIEW_SELECTCOLUMNS, active);
	// the Processes view's command too; enabled while either is active (OnFrameIdle keeps it so)
	Frame()->GetUI().UIEnable(ID_VIEW_LOWERPANE, active);
	Frame()->GetUI().UIEnable(ID_VIEW_PROCESSTREE, active);
	if (active) {
		Frame()->GetUI().UISetCheck(ID_VIEW_LOWERPANE, m_LowerPane);
		Frame()->GetUI().UISetCheck(ID_VIEW_PROCESSTREE, m_TreeMode);
	}
	if (active) {
		UpdateStatus();
		m_Tree.SetFocus();
	}
}

void CWslView::OnFrameIdle() {
	// the Processes view disables it when it updates its commands, which it may do while hidden (a refresh)
	auto& ui = Frame()->GetUI();
	ui.UIEnable(ID_VIEW_LOWERPANE, true);
	ui.UISetCheck(ID_VIEW_LOWERPANE, m_LowerPane);
	ui.UIEnable(ID_VIEW_PROCESSTREE, true);
	ui.UISetCheck(ID_VIEW_PROCESSTREE, m_TreeMode);
	// a process's (a thread's row: its process's), while it runs
	auto row = GetSelectedRow();
	ui.UIEnable(ID_VIEW_PROPERTIES, row && !row->Exited);
}

void CWslView::SaveLayout() const {
	// the splitter keeps its position while the lower pane is hidden
	auto& settings = AppSettings::Get();
	settings.WslSplitterPos(m_Splitter.GetSplitterPosPct());
	settings.Save();
	m_Pane.SaveColumns();
}

LRESULT CWslView::OnToggleLowerPane(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_LowerPane = !m_LowerPane;
	m_Splitter.SetSinglePaneMode(m_LowerPane ? SPLIT_PANE_NONE : SPLIT_PANE_TOP);
	if (m_LowerPane)
		UpdateDetails();
	else
		m_Pane.SetProcess(std::nullopt);	// asked again (and shown afresh) when the pane is shown
	auto& settings = AppSettings::Get();
	settings.WslLowerPane(m_LowerPane);
	settings.Save();
	Frame()->GetUI().UISetCheck(ID_VIEW_LOWERPANE, m_LowerPane);
	return 0;
}

LRESULT CWslView::OnToggleTree(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_TreeMode = !m_TreeMode;
	auto& settings = AppSettings::Get();
	settings.WslTreeMode(m_TreeMode);
	settings.Save();
	// the rows stay (their items go and come back in their new places), so the selection is found again by its row
	auto selected = GetSelectedRow();
	m_Tree.BeginUpdate();
	ArrangeTree();
	if (m_SortColumn >= 0)
		Sort();
	m_Tree.EndUpdate();
	if (selected && selected->Item)
		m_Tree.SelectItem(selected->Item);
	Frame()->GetUI().UISetCheck(ID_VIEW_PROCESSTREE, m_TreeMode);
	return 0;
}

LRESULT CWslView::OnSelectionChanged(int /*idCtrl*/, LPNMHDR /*hdr*/, BOOL& /*bHandled*/) {
	if (m_LowerPane)
		SetTimer(DetailsTimerId, DetailsDelay);
	return 0;
}

LRESULT CWslView::OnTimer(UINT /*uMsg*/, WPARAM id, LPARAM /*lParam*/, BOOL& bHandled) {
	if (id != DetailsTimerId) {
		bHandled = FALSE;
		return 0;
	}
	KillTimer(DetailsTimerId);
	UpdateDetails();
	return 0;
}

void CWslView::UpdateDetails() {
	if (!m_LowerPane)
		return;
	std::optional<CWslLowerPane::Target> target;
	if (auto row = GetSelectedRow(); row && !row->IsDistro) {
		Row const* process = row;
		if (row->IsThread) {
			auto it = row->Parent ? m_Processes.find(*row->Parent) : m_Processes.end();
			process = it != m_Processes.end() ? &it->second : nullptr;
		}
		// an exited one too, while its row stays: the helper says it's gone (or its PID another's), and the page says so
		if (process)
			target = CWslLowerPane::Target{ process->Distro, process->Process.Pid, process->Process.StartTicks };
	}
	if (target == m_Pane.GetProcess())
		return;
	m_Pane.SetProcess(std::move(target));
	RequestDetails();
}

void CWslView::RequestDetails() {
	auto& target = m_Pane.GetProcess();
	if (!m_LowerPane || !target)
		return;
	if (auto it = m_Monitors.find(target->Distro); it != m_Monitors.end() && it->second.Helper->IsRunning() && it->second.Helper->GetSystem())
		Request(it->first, it->second);
}

void CWslView::Request(std::wstring const& distro, Monitor& monitor) {
	auto& target = m_Pane.GetProcess();
	auto rollup = WantsRollup();
	if (m_LowerPane && target && target->Distro == distro)
		monitor.Helper->Request(m_ShowThreads, target->Pid, m_Pane.GetWantedKinds(), rollup);
	else
		monitor.Helper->Request(m_ShowThreads, 0, WslDetailKind::None, rollup);
}

bool CWslView::WantsRollup() const {
	return std::ranges::any_of(m_Columns, [](auto c) { return c == Column::Pss || c == Column::Uss || c == Column::Dirty; });
}

void CWslView::OnFontChanged(HFONT font) {
	m_Tree.SetFont(font);
	m_Pane.SetListFont(font);
	m_Filter.SetFont(font);
	// the bar's buttons and band (and the filter's) take the font's size
	m_BarFont.SetUserFont(font);
	LayoutBar();
}

void CWslView::OnThemeChanged(bool dark) {
	m_Tree.SetBkColor(dark ? DarkMode::getViewBackgroundColor() : ::GetSysColor(COLOR_WINDOW));
	m_Tree.SetTextColor(dark ? DarkMode::getViewTextColor() : ::GetSysColor(COLOR_WINDOWTEXT));
	m_Tree.Invalidate();
}

LRESULT CWslView::OnRunning(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<RunningState> state(reinterpret_cast<RunningState*>(lParam));
	m_Running = state->Running;
	SyncDistros(*state);

	// a helper for each running WSL 2 distribution (WSL 1's processes are Windows processes)
	std::unordered_set<std::wstring> running;
	if (m_Running)
		for (auto& name : *m_Running)
			if (auto it = m_Distros.find(name); it != m_Distros.end() && it->second.Info.Version >= 2)
				running.insert(name);
	for (auto it = m_Monitors.begin(); it != m_Monitors.end(); ) {
		if (running.contains(it->first) && it->second.Helper->IsRunning()) {
			++it;
			continue;
		}
		// stopped: its processes and threads are gone
		for (auto rows : { &m_Processes, &m_Threads })
			for (auto& [key, row] : *rows)
				if (row.Distro == it->first && !row.Exited) {
					row.Exited = true;
					row.ExitTicks = Highlight::ExitedTicks();
				}
		it = m_Monitors.erase(it);
	}
	for (auto& name : running) {
		if (m_Monitors.contains(name))
			continue;
		auto helper = std::make_unique<WslProcessMonitor>();
		// as root: the lower pane reads any process's details (the default user's helper only its own processes')
		if (helper->Start(name, true))
			m_Monitors[name].Helper = std::move(helper);
	}
	for (auto& [name, row] : m_Distros)
		row.Running = running.contains(name);

	m_Tree.BeginUpdate();
	ArrangeTree();
	if (m_SortColumn >= 0)
		Sort();
	m_Tree.EndUpdate();
	UpdateStatus();
	return 0;
}

void CWslView::SyncDistros(RunningState const& state) {
	// the installed ones; a distribution that's gone takes its rows with it
	for (auto it = m_Distros.begin(); it != m_Distros.end(); ) {
		auto name = it->first;
		if (std::ranges::any_of(state.Distros, [&](auto& d) { return d.Name == name; })) {
			++it;
			continue;
		}
		std::erase_if(m_Processes, [&](auto& pair) { return pair.second.Distro == name; });
		std::erase_if(m_Threads, [&](auto& pair) { return pair.second.Distro == name; });
		if (it->second.Item)
			m_Tree.DeleteItem(it->second.Item);
		m_Monitors.erase(name);
		it = m_Distros.erase(it);
	}
	for (auto& d : state.Distros) {
		auto [it, inserted] = m_Distros.try_emplace(d.Name);
		auto& row = it->second;
		row.IsDistro = true;
		row.Distro = d.Name;
		row.Info = d;
		if (inserted) {
			row.Item = m_Tree.InsertItem(TLV_ROOT, TLV_LAST, LPSTR_TEXTCALLBACK, Frame()->GetIconIndex(IDI_WSL),
				reinterpret_cast<LPARAM>(&row));
			row.ParentItem = TLV_ROOT;
		}
	}
}

void CWslView::OnRefresh(bool /*active*/) {
	auto selected = GetSelectedRow();
	std::optional<Key> selectedProcess, selectedThread;
	std::wstring selectedDistro;
	if (selected) {
		if (selected->IsDistro)
			selectedDistro = selected->Distro;
		else if (selected->IsThread)
			selectedThread = Key{ selected->Distro, selected->Thread.Tid, selected->Thread.StartTicks };
		else
			selectedProcess = Key{ selected->Distro, selected->Process.Pid, selected->Process.StartTicks };
	}

	// the exited ones count down, and go
	for (auto rows : { &m_Processes, &m_Threads })
		for (auto it = rows->begin(); it != rows->end(); ) {
			auto& row = it->second;
			if (row.NewTicks > 0)
				row.NewTicks--;
			if (row.Exited && --row.ExitTicks <= 0) {
				DeleteItem(row);
				it = rows->erase(it);
				continue;
			}
			++it;
		}
	// each helper's frame (from the previous refresh's request), and the next request
	for (auto& [name, monitor] : m_Monitors) {
		if (!monitor.Helper->IsRunning())
			continue;	// the next poll drops it
		if (auto frame = monitor.Helper->TakeFrame()) {
			monitor.Last = std::move(*frame);
			SyncProcesses(name, monitor);
			// the selected process's details, if the frame has them
			if (m_LowerPane)
				if (auto& target = m_Pane.GetProcess(); target && target->Distro == name)
					m_Pane.Update(monitor.Last, monitor.System);
		}
		if (monitor.Helper->GetSystem())
			Request(name, monitor);
	}
	// a stopped distribution's history goes on, with gaps
	for (auto& [name, history] : m_History)
		if (auto it = m_Distros.find(name); it == m_Distros.end() || !it->second.Running)
			history->Push({});

	m_Tree.BeginUpdate();
	ArrangeTree();
	if (m_SortColumn >= 0)
		Sort();
	m_Tree.EndUpdate();

	HTLITEM hSelect = nullptr;
	if (selectedProcess) {
		if (auto it = m_Processes.find(*selectedProcess); it != m_Processes.end())
			hSelect = it->second.Item;
	}
	else if (selectedThread) {
		if (auto it = m_Threads.find(*selectedThread); it != m_Threads.end())
			hSelect = it->second.Item;
	}
	else if (!selectedDistro.empty()) {
		if (auto it = m_Distros.find(selectedDistro); it != m_Distros.end())
			hSelect = it->second.Item;
	}
	if (hSelect)
		m_Tree.SelectItem(hSelect, false);
	UpdateStatus();
}

void CWslView::SyncProcesses(std::wstring const& distro, Monitor& monitor) {
	if (auto system = monitor.Helper->GetSystem())
		monitor.System = *system;
	auto& frame = monitor.Last;
	// CPU: the share of all of the VM's processors' ticks since the last frame
	uint64_t totalDelta = monitor.PrevTotalTicks && frame.CpuTotalTicks > monitor.PrevTotalTicks ? frame.CpuTotalTicks - monitor.PrevTotalTicks : 0;
	monitor.PrevTotalTicks = frame.CpuTotalTicks;

	std::unordered_map<uint32_t, uint64_t> starts;	// pid to start, for the parents' keys
	for (auto& p : frame.Processes)
		starts[p.Pid] = p.StartTicks;

	auto& distroRow = m_Distros[distro];
	distroRow.Processes = 0;
	distroRow.Threads = 0;
	distroRow.Cpu = 0;
	distroRow.Resident = 0;
	distroRow.Pss = 0;
	distroRow.HasPss = frame.HasRollup;
	std::unordered_set<Key, KeyHash> live;
	for (auto& p : frame.Processes) {
		Key key{ distro, p.Pid, p.StartTicks };
		live.insert(key);
		auto [it, inserted] = m_Processes.try_emplace(key);
		auto& row = it->second;
		if (inserted) {
			row.Distro = distro;
			row.NewTicks = monitor.Loaded ? Highlight::NewTicks() : 0;
			row.StartTime = p.StartTime(frame.UptimeSeconds, frame.ReadTime, monitor.System.ClockTicks);
		}
		auto ticks = p.UserTicks + p.SystemTicks;
		row.Cpu = row.HasPrev && totalDelta && ticks >= row.PrevTicks ? 100.0f * float(ticks - row.PrevTicks) / totalDelta : 0;
		row.PrevTicks = ticks;
		row.HasPrev = true;
		row.Process = p;
		if (auto parent = starts.find(p.ParentPid); parent != starts.end() && p.ParentPid != p.Pid)
			row.Parent = Key{ distro, p.ParentPid, parent->second };
		else
			row.Parent.reset();
		distroRow.Processes++;
		distroRow.Threads += p.Threads;
		distroRow.Cpu += row.Cpu;
		distroRow.Resident += p.ResidentBytes;
		distroRow.Pss += p.Pss;
	}
	auto& history = m_History[distro];
	if (!history)
		history = std::make_shared<WslDistroHistory>();
	WslDistroSample sample;
	sample.Running = true;
	sample.Cpu = distroRow.Cpu;
	sample.Resident = distroRow.Resident;
	sample.Processes = distroRow.Processes;
	sample.Threads = distroRow.Threads;
	if (frame.MemTotal) {
		sample.VmTotal = frame.MemTotal;
		sample.VmUsed = frame.MemTotal - (std::min)(frame.MemAvailable, frame.MemTotal);
	}
	history->Push(sample);
	for (auto& [key, row] : m_Processes)
		if (row.Distro == distro && !row.Exited && !live.contains(key)) {
			row.Exited = true;
			row.ExitTicks = Highlight::ExitedTicks();
			row.NewTicks = 0;
		}
	monitor.Loaded = true;
	// a frame asked for before Show Threads was turned on has none: the threads stay as they were
	if (m_ShowThreads && frame.HasThreads)
		SyncThreads(distro, monitor, starts, totalDelta);
}

void CWslView::SyncThreads(std::wstring const& distro, Monitor& monitor, std::unordered_map<uint32_t, uint64_t> const& starts, uint64_t totalDelta) {
	auto& frame = monitor.Last;
	// CPU: the same share of the VM's processors as the processes'
	std::unordered_set<Key, KeyHash> live;
	for (auto& t : frame.Threads) {
		auto start = starts.find(t.Pid);
		if (start == starts.end())
			continue;	// its process isn't in the frame (it started between the helper's reads)
		Key key{ distro, t.Tid, t.StartTicks };
		live.insert(key);
		auto [it, inserted] = m_Threads.try_emplace(key);
		auto& row = it->second;
		if (inserted) {
			row.IsThread = true;
			row.Distro = distro;
			row.NewTicks = monitor.ThreadsLoaded ? Highlight::NewTicks() : 0;
			WslProcess p;
			p.StartTicks = t.StartTicks;
			row.StartTime = p.StartTime(frame.UptimeSeconds, frame.ReadTime, monitor.System.ClockTicks);
		}
		Key parent{ distro, t.Pid, start->second };
		auto ticks = t.UserTicks + t.SystemTicks;
		row.Cpu = row.HasPrev && totalDelta && ticks >= row.PrevTicks ? 100.0f * float(ticks - row.PrevTicks) / totalDelta : 0;
		row.PrevTicks = ticks;
		row.HasPrev = true;
		row.Thread = t;
		row.Parent = parent;
		if (auto process = m_Processes.find(parent); process != m_Processes.end())
			row.User = process->second.Process.User;
	}
	for (auto& [key, row] : m_Threads)
		if (row.Distro == distro && !row.Exited && !live.contains(key)) {
			row.Exited = true;
			row.ExitTicks = Highlight::ExitedTicks();
			row.NewTicks = 0;
		}
	monitor.ThreadsLoaded = true;
}

bool CWslView::Matches(Row const& row) const {
	auto& p = row.Process;
	return m_Filter.GetQuery().Matches({ { L"Process", p.Name }, { L"PID", std::to_wstring(p.Pid) }, { L"User", p.User },
		{ L"Command Line", p.CommandLine }, { L"Distribution", row.Distro } });
}

void CWslView::DeleteItem(Row& row) {
	if (!row.Item)
		return;
	// the subtree goes with the item: its rows' items are gone too
	std::vector<HTLITEM> gone{ row.Item };
	for (size_t i = 0; i < gone.size(); i++)
		for (auto rows : { &m_Processes, &m_Threads })
			for (auto& [key, child] : *rows)
				if (child.Item && child.ParentItem == gone[i]) {
					gone.push_back(child.Item);
					child.Item = nullptr;
					child.ParentItem = nullptr;
				}
	m_Tree.DeleteItem(row.Item);
	row.Item = nullptr;
	row.ParentItem = nullptr;
}

void CWslView::ArrangeTree() {
	// where each process row belongs: under its parent while that's shown (in tree mode), else its distribution
	auto shown = [&](Row const& row) {
		return m_Distros.contains(row.Distro) && Matches(row);
	};
	auto placeOf = [&](Row const& row) -> Row* {
		if (m_TreeMode && row.Parent)
			if (auto parent = m_Processes.find(*row.Parent); parent != m_Processes.end() && shown(parent->second))
				return &parent->second;
		auto distro = m_Distros.find(row.Distro);
		return distro == m_Distros.end() ? nullptr : &distro->second;
	};
	// rows that shouldn't be where they are (or at all) go, with their subtrees
	for (auto& [key, row] : m_Processes) {
		if (!row.Item)
			continue;
		auto place = placeOf(row);
		if (!shown(row) || !place || !place->Item || place->Item != row.ParentItem)
			DeleteItem(row);
	}
	// then come back, parents before their children, each pass in PID order (unsorted siblings, the flat list
	// especially, would otherwise be in the map's order)
	std::vector<Row*> pending;
	for (auto& [key, row] : m_Processes)
		if (!row.Item && shown(row))
			pending.push_back(&row);
	std::ranges::sort(pending, [](Row* a, Row* b) { return a->Process.Pid < b->Process.Pid; });
	for (bool added = true; added; ) {
		added = false;
		for (auto prow : pending) {
			auto& row = *prow;
			if (row.Item)
				continue;
			auto place = placeOf(row);
			if (!place || !place->Item)
				continue;
			row.Item = m_Tree.InsertItem(place->Item, TLV_LAST, LPSTR_TEXTCALLBACK, Frame()->GetIconIndex(IDI_PROCESS),
				reinterpret_cast<LPARAM>(&row));
			row.ParentItem = place->Item;
			added = true;
		}
	}
	// threads under their processes (first, before the child processes), while their processes are in the tree
	auto processOf = [&](Row const& thread) -> Row* {
		if (!m_ShowThreads || !thread.Parent)
			return nullptr;
		auto process = m_Processes.find(*thread.Parent);
		return process != m_Processes.end() && process->second.Item ? &process->second : nullptr;
	};
	std::vector<std::pair<Row*, Row*>> added;	// thread, process
	for (auto& [key, row] : m_Threads) {
		auto process = processOf(row);
		if (row.Item && (!process || process->Item != row.ParentItem))
			DeleteItem(row);
		if (!row.Item && process)
			added.emplace_back(&row, process);
	}
	// each one first: the highest TIDs first, so a process's threads are in TID order (unless sorted)
	std::ranges::sort(added, [](auto& a, auto& b) { return a.first->Thread.Tid > b.first->Thread.Tid; });
	for (auto& [row, process] : added) {
		row->Item = m_Tree.InsertItem(process->Item, TLV_FIRST, LPSTR_TEXTCALLBACK, Frame()->GetIconIndex(IDI_THREADS),
			reinterpret_cast<LPARAM>(row));
		row->ParentItem = process->Item;
	}
}

void CWslView::UpdateStatus() {
	if (!m_Active)
		return;
	std::wstring text;
	if (!m_Running)
		text = m_Distros.empty() ? L"WSL isn't installed (wsl.exe didn't run)" : L"wsl.exe didn't run";
	else {
		int running = 0, processes = 0;
		uint32_t threads = 0;
		for (auto& [name, row] : m_Distros)
			if (row.Running) {
				running++;
				processes += row.Processes;
				threads += row.Threads;
			}
		text = std::format(L"{} distributions, {} running; {} processes, {} threads", m_Distros.size(), running, processes, threads);
		// the VM's memory, shared by its distributions
		for (auto& [name, monitor] : m_Monitors)
			if (monitor.Last.MemTotal) {
				text += std::format(L"; WSL VM memory: {} of {} in use", FormatHelper::FormatBytes(monitor.Last.MemTotal - monitor.Last.MemAvailable),
					FormatHelper::FormatBytes(monitor.Last.MemTotal));
				break;
			}
	}
	Frame()->SetStatusText(0, text.c_str());
}

LRESULT CWslView::OnFind(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the page's filter while the pane has the focus
	if (m_LowerPane && m_Pane.HasFocus()) {
		m_Pane.FocusFilter();
		return 0;
	}
	m_Filter.Focus();
	return 0;
}

LRESULT CWslView::OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_Filter.Changed();
	return 0;
}

LRESULT CWslView::OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto di = reinterpret_cast<NMTLVDISPINFO*>(hdr);
	auto& row = *reinterpret_cast<Row*>(m_Tree.GetItemData(di->hItem));
	if (di->iSubItem < (int)m_Columns.size())
		wcsncpy_s(di->pszText, di->cchTextMax, GetColumnText(row, m_Columns[di->iSubItem]).c_str(), _TRUNCATE);
	return 0;
}

std::wstring CWslView::GetColumnText(Row const& row, Column column) const {
	if (row.IsDistro) {
		switch (column) {
			case Column::Name: return row.Distro + (row.Info.Default ? L" (default)" : L"");
			case Column::State:
				if (row.Info.Version < 2)
					return row.Running ? L"Running (WSL 1)" : L"Stopped (WSL 1)";
				return row.Running ? L"Running" : L"Stopped";
			case Column::Cpu: return row.Running ? std::format(L"{:.2f}", row.Cpu) : L"";
			case Column::Resident: return row.Running ? FormatHelper::FormatSize(row.Resident) : L"";
			case Column::Pss: return row.Running && row.HasPss ? FormatHelper::FormatSize(row.Pss) : L"";
			case Column::Processes: return row.Running ? std::to_wstring(row.Processes) : L"";
			case Column::Threads: return row.Running ? std::to_wstring(row.Threads) : L"";
			case Column::CommandLine: return row.Info.BasePath;
		}
		return L"";
	}
	auto monitor = m_Monitors.find(row.Distro);
	uint32_t clock = monitor != m_Monitors.end() ? monitor->second.System.ClockTicks : 100;
	if (row.IsThread) {
		// its TID in the PID column (a Linux thread's ID is in the PIDs' space), its process's in Parent PID
		auto& t = row.Thread;
		switch (column) {
			case Column::Name: return t.Name;
			case Column::Pid: return std::to_wstring(t.Tid);
			case Column::ParentPid: return std::to_wstring(t.Pid);
			case Column::User: return row.User;
			case Column::State: return row.Exited ? L"Exited" : WslProtocol::StateName(t.State);
			case Column::Cpu: return row.Cpu >= 0.005f ? std::format(L"{:.2f}", row.Cpu) : L"";
			case Column::CpuTime: return FormatHelper::FormatTimeSpan(int64_t((t.UserTicks + t.SystemTicks) * 10'000'000 / std::max(1u, clock)));
			case Column::StartTime: return row.StartTime ? FormatHelper::FormatDateTime(row.StartTime) : L"";
		}
		return L"";
	}
	auto& p = row.Process;
	switch (column) {
		case Column::Name: return p.Name;
		case Column::Pid: return std::to_wstring(p.Pid);
		case Column::ParentPid: return std::to_wstring(p.ParentPid);
		case Column::User: return p.User;
		case Column::State: return row.Exited ? L"Exited" : WslProtocol::StateName(p.State);
		case Column::Cpu: return row.Cpu >= 0.005f ? std::format(L"{:.2f}", row.Cpu) : L"";
		case Column::CpuTime: return FormatHelper::FormatTimeSpan(int64_t((p.UserTicks + p.SystemTicks) * 10'000'000 / std::max(1u, clock)));
		case Column::Threads: return std::to_wstring(p.Threads);
		case Column::Resident: return FormatHelper::FormatSize(p.ResidentBytes);
		case Column::Virtual: return FormatHelper::FormatSize(p.VirtualBytes);
		case Column::StartTime: return row.StartTime ? FormatHelper::FormatDateTime(row.StartTime) : L"";
		case Column::CommandLine: return p.CommandLine;
		case Column::Private: return p.HasMemory ? FormatHelper::FormatSize(p.RssAnon) : L"";
		case Column::Shared: return p.HasMemory ? FormatHelper::FormatSize(p.RssFile + p.RssShmem) : L"";
		case Column::Swap: return p.HasMemory && p.Swap ? FormatHelper::FormatSize(p.Swap) : L"";
		case Column::Executable: return p.Executable;
		case Column::WorkingDirectory: return p.WorkingDirectory;
		case Column::ProcessGroup: return std::to_wstring(p.ProcessGroup);
		case Column::Session: return std::to_wstring(p.Session);
		case Column::Terminal: return WslProtocol::TerminalName(p.Terminal);
		case Column::Cgroup: return p.Cgroup;
		case Column::PidNamespace: return p.PidNamespace ? std::to_wstring(p.PidNamespace) : L"";
		case Column::Pss: return p.HasRollup ? FormatHelper::FormatSize(p.Pss) : L"";
		case Column::Uss: return p.HasRollup ? FormatHelper::FormatSize(p.Uss) : L"";
		case Column::Dirty: return p.HasRollup ? FormatHelper::FormatSize(p.Dirty) : L"";
	}
	return L"";
}

LRESULT CWslView::OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	if (hdr->hwndFrom != m_Tree) {
		bHandled = FALSE;
		return 0;
	}
	auto cd = reinterpret_cast<NMTLVCUSTOMDRAW*>(hdr);
	if (cd->nmcd.dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW;
	if ((cd->nmcd.dwDrawStage & CDDS_ITEMPREPAINT) == CDDS_ITEMPREPAINT && cd->hItem) {
		auto& row = *reinterpret_cast<Row*>(m_Tree.GetItemData(cd->hItem));
		bool dark = WTLHelper::IsDarkMode();
		if (row.IsDistro) {
			if (!row.Running)
				cd->clrText = dark ? RGB(128, 128, 128) : RGB(140, 140, 140);
		}
		else if (row.Exited) {
			cd->clrTextBk = dark ? RGB(128, 0, 0) : RGB(255, 160, 160);
			cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
		}
		else if (row.NewTicks > 0) {
			cd->clrTextBk = dark ? RGB(0, 96, 0) : RGB(160, 255, 160);
			cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
		}
		else if (!row.IsThread && row.Process.IsWslInit()) {
			// WSL's own (its init, plan9, SessionLeader, Relay: /init), muted as the system's are
			cd->clrText = dark ? RGB(140, 160, 200) : RGB(70, 90, 150);
		}
		return CDRF_NEWFONT;
	}
	return CDRF_DODEFAULT;
}

LRESULT CWslView::OnSort(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto ns = reinterpret_cast<NMTLVSORT*>(hdr);
	m_SortColumn = (int)m_Columns[ns->iSubItem];
	m_SortAscending = ns->iDirection > 0;
	auto selected = m_Tree.GetSelectedItem();
	Sort();
	if (selected)
		m_Tree.SelectItem(selected, false);
	return 0;
}

void CWslView::Sort() {
	m_Tree.SortChildren(TLV_ROOT, CompareItems, reinterpret_cast<LPARAM>(this), true);
}

int CALLBACK CWslView::CompareItems(HTLITEM h1, HTLITEM h2, LPARAM lParam) {
	auto view = reinterpret_cast<CWslView*>(lParam);
	auto& r1 = *reinterpret_cast<Row*>(view->m_Tree.GetItemData(h1));
	auto& r2 = *reinterpret_cast<Row*>(view->m_Tree.GetItemData(h2));
	// a process's threads before its child processes, whichever the direction
	if (r1.IsThread != r2.IsThread)
		return r1.IsThread ? -1 : 1;
	auto result = view->CompareRows(r1, r2);
	return view->m_SortAscending ? result : -result;
}

int CWslView::CompareRows(Row& r1, Row& r2) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	auto column = (Column)m_SortColumn;
	if (r1.IsDistro && r2.IsDistro) {
		switch (column) {
			case Column::Cpu: return compare(r1.Cpu, r2.Cpu);
			case Column::Resident: return compare(r1.Resident, r2.Resident);
			case Column::Pss: return compare(r1.Pss, r2.Pss);
			case Column::Processes: return compare(r1.Processes, r2.Processes);
			case Column::Threads: return compare(r1.Threads, r2.Threads);
		}
	}
	else if (r1.IsThread && r2.IsThread) {
		auto& t1 = r1.Thread;
		auto& t2 = r2.Thread;
		switch (column) {
			case Column::Pid: return compare(t1.Tid, t2.Tid);
			case Column::Cpu: return compare(r1.Cpu, r2.Cpu);
			case Column::CpuTime: return compare(t1.UserTicks + t1.SystemTicks, t2.UserTicks + t2.SystemTicks);
			case Column::StartTime: return compare(r1.StartTime, r2.StartTime);
		}
	}
	else if (!r1.IsDistro && !r2.IsDistro) {
		auto& p1 = r1.Process;
		auto& p2 = r2.Process;
		switch (column) {
			case Column::Pid: return compare(p1.Pid, p2.Pid);
			case Column::ParentPid: return compare(p1.ParentPid, p2.ParentPid);
			case Column::Cpu: return compare(r1.Cpu, r2.Cpu);
			case Column::CpuTime: return compare(p1.UserTicks + p1.SystemTicks, p2.UserTicks + p2.SystemTicks);
			case Column::Threads: return compare(p1.Threads, p2.Threads);
			case Column::Resident: return compare(p1.ResidentBytes, p2.ResidentBytes);
			case Column::Virtual: return compare(p1.VirtualBytes, p2.VirtualBytes);
			case Column::Private: return compare(p1.RssAnon, p2.RssAnon);
			case Column::Shared: return compare(p1.RssFile + p1.RssShmem, p2.RssFile + p2.RssShmem);
			case Column::Swap: return compare(p1.Swap, p2.Swap);
			case Column::Pss: return compare(p1.Pss, p2.Pss);
			case Column::Uss: return compare(p1.Uss, p2.Uss);
			case Column::Dirty: return compare(p1.Dirty, p2.Dirty);
			case Column::ProcessGroup: return compare(p1.ProcessGroup, p2.ProcessGroup);
			case Column::Session: return compare(p1.Session, p2.Session);
			case Column::PidNamespace: return compare(p1.PidNamespace, p2.PidNamespace);
			case Column::StartTime: return compare(r1.StartTime, r2.StartTime);
		}
	}
	return ::_wcsicmp(GetColumnText(r1, column).c_str(), GetColumnText(r2, column).c_str());
}

CWslView::Row* CWslView::GetSelectedRow() const {
	auto hItem = m_Tree.GetSelectedItem();
	return hItem ? reinterpret_cast<Row*>(m_Tree.GetItemData(hItem)) : nullptr;
}

LRESULT CWslView::OnRightClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto ia = reinterpret_cast<NMITEMACTIVATE*>(hdr);
	auto row = GetSelectedRow();
	if (ia->iItem < 0 || !row)
		return 0;
	CPoint pt(ia->ptAction);
	m_Tree.GetListCtrl().ClientToScreen(&pt);
	ShowContextMenu(*row, pt);
	return 0;
}

LRESULT CWslView::OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	// a page's that it left (no row selected): not the tree's
	if (m_LowerPane && m_Pane.HasFocus())
		return 0;
	// the header's
	CPoint ptHeader(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
	CRect rcHeader;
	m_Tree.GetHeader().GetWindowRect(&rcHeader);
	if (rcHeader.PtInRect(ptHeader)) {
		HDHITTESTINFO hit{};
		hit.pt = ptHeader;
		m_Tree.GetHeader().ScreenToClient(&hit.pt);
		m_Tree.GetHeader().HitTest(&hit);
		m_MenuColumn = hit.iItem >= 0 && hit.iItem < (int)m_Columns.size() ? (int)m_Columns[hit.iItem] : -1;
		CMenu menu;
		Frame()->ShowContextMenu(ColumnLayout::PrepareHeaderMenu(menu, m_MenuColumn, s_Columns), ptHeader, TPM_RIGHTBUTTON);
		return 0;
	}
	// from the keyboard (-1, -1); a mouse click has its menu from NM_RCLICK
	auto hItem = m_Tree.GetSelectedItem();
	if (GET_X_LPARAM(lParam) != -1 || GET_Y_LPARAM(lParam) != -1 || !hItem) {
		bHandled = FALSE;
		return 0;
	}
	CRect rc;
	m_Tree.GetItemRect(hItem, &rc);
	CPoint pt(rc.left + 40, rc.bottom);
	m_Tree.GetListCtrl().ClientToScreen(&pt);
	ShowContextMenu(*reinterpret_cast<Row*>(m_Tree.GetItemData(hItem)), pt);
	return 0;
}

void CWslView::ShowDistroMenu(Row const& row, POINT pt) {
	enum { Properties = 1, OpenShell, Start, Terminate, SetDefault, Shutdown, Copy, Find, GoToVm };
	auto& d = row.Info;
	bool busy = m_ActionsRunning > 0;
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, Properties, L"P&roperties...\tAlt+Enter");
	menu.SetMenuDefaultItem(Properties);
	menu.AppendMenu(MF_STRING, OpenShell, L"Open &Shell");
	menu.AppendMenu(MF_STRING | (row.Running ? 0 : MF_GRAYED), Find, L"&Find Files...");
	// the WSL 2 VM's Windows process (vmmemWSL: its memory and processors), shared by the running distributions
	uint32_t vm = 0;
	if (d.Version >= 2)
		for (auto& p : Frame()->GetProcessManager().GetProcesses())
			if (auto wsl = WslWindowsProcess::Parse(p->GetImageName(), L""); wsl && wsl->IsVm) {
				vm = p->Id;
				break;
			}
	menu.AppendMenu(MF_STRING | (vm && row.Running ? 0 : MF_GRAYED), GoToVm, L"Go to &VM Process (vmmemWSL)");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (!row.Running && !busy ? 0 : MF_GRAYED), Start, L"S&tart");
	menu.AppendMenu(MF_STRING | (row.Running && !busy ? 0 : MF_GRAYED), Terminate, L"Ter&minate...");
	menu.AppendMenu(MF_STRING | (!d.Default && !busy ? 0 : MF_GRAYED), SetDefault, L"Set as &Default");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (!busy ? 0 : MF_GRAYED), Shutdown, L"Shut Down &WSL...");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, Copy, L"&Copy\tCtrl+C");
	auto name = row.Distro;
	switch (::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, m_hWnd, nullptr)) {
		case Properties:
		{
			BOOL handled;
			OnProperties(0, ID_VIEW_PROPERTIES, nullptr, handled);
			break;
		}
		case OpenShell:
			// a console of its own (the default terminal hosts it), as the distribution's default user, in its home
			if ((INT_PTR)::ShellExecute(m_hWnd, nullptr, L"wsl.exe", (L"-d " + name + L" --cd ~").c_str(), nullptr, SW_SHOWNORMAL) <= 32)
				AtlMessageBox(m_hWnd, std::format(L"Can't run wsl.exe: {}", WinSys::Helpers::GetErrorText(::GetLastError())).c_str(), IDR_MAINFRAME, MB_ICONERROR);
			else
				PollNow();
			break;
		case Start:
			RunAction(L"Start " + name, [name](std::wstring& error) { return WslDistros::Start(name, error); });
			break;
		case Terminate:
			if (AtlMessageBox(m_hWnd, std::format(L"Terminate {}?\n\nIts processes end, and its shells close.", name).c_str(), IDR_MAINFRAME,
				MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK)
				RunAction(L"Terminate " + name, [name](std::wstring& error) { return WslDistros::Terminate(name, error); });
			break;
		case SetDefault:
			RunAction(L"Set " + name + L" as the default", [name](std::wstring& error) { return WslDistros::SetDefault(name, error); });
			break;
		case Shutdown:
			if (AtlMessageBox(m_hWnd, L"Shut down WSL?\n\nEvery distribution ends with its processes and shells, and the WSL 2 VM stops.",
				IDR_MAINFRAME, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK)
				RunAction(L"Shut down WSL", [](std::wstring& error) { return WslDistros::Shutdown(error); });
			break;
		case Copy:
		{
			BOOL handled;
			OnCopy(0, 0, nullptr, handled);
			break;
		}
		case Find:
			FindFiles(name);
			break;
		case GoToVm:
			Frame()->GoToProcess(vm);
			break;
	}
}

void CWslView::RunAction(std::wstring what, std::function<bool(std::wstring&)> action) {
	m_ActionsRunning++;
	std::thread([hWnd = m_hWnd, what = std::move(what), action = std::move(action)] {
		auto result = std::make_unique<ActionResult>();
		result->What = std::move(what);
		result->Ok = action(result->Error);
		if (::PostMessage(hWnd, WM_WSL_ACTION, 0, reinterpret_cast<LPARAM>(result.get())))
			result.release();
		}).detach();
}

LRESULT CWslView::OnActionDone(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<ActionResult> result(reinterpret_cast<ActionResult*>(lParam));
	m_ActionsRunning--;
	PollNow();
	if (!result->Ok)
		AtlMessageBox(m_hWnd, std::format(L"{} failed: {}", result->What, result->Error).c_str(), IDR_MAINFRAME, MB_ICONERROR);
	return 0;
}

void CWslView::PollNow() {
	{
		std::lock_guard lock(m_PollLock);
		m_PollNow = true;
	}
	m_PollWake.notify_all();
}

void CWslView::ShowContextMenu(Row const& row, POINT pt) {
	if (row.IsDistro) {
		ShowDistroMenu(row, pt);
		return;
	}
	// a signal goes to a thread's whole process (kill): offered for processes only
	bool process = !row.IsDistro && !row.IsThread && !row.Exited;
	enum { Properties = 1, Terminate, Kill, Suspend, Resume, Renice, Copy, CopyCommandLine, FirstSignal = 100 };
	CMenu menu;
	menu.CreatePopupMenu();
	// a thread's row: its process's
	menu.AppendMenu(MF_STRING | (!row.IsDistro && !row.Exited ? 0 : MF_GRAYED), Properties, L"P&roperties...	Alt+Enter");
	menu.SetMenuDefaultItem(Properties);
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (process ? 0 : MF_GRAYED), Terminate, L"&Terminate (SIGTERM)");
	menu.AppendMenu(MF_STRING | (process ? 0 : MF_GRAYED), Kill, L"&Kill (SIGKILL)");
	// stopped: by a signal or a debugger (T), or traced (t)
	bool stopped = row.Process.State == L'T' || row.Process.State == L't';
	menu.AppendMenu(MF_STRING | (process && !stopped ? 0 : MF_GRAYED), Suspend, L"&Suspend (SIGSTOP)");
	menu.AppendMenu(MF_STRING | (process && stopped ? 0 : MF_GRAYED), Resume, L"Res&ume (SIGCONT)");
	CMenu signals;
	signals.CreatePopupMenu();
	auto all = WslDistros::Signals();
	for (int i = 0; i < (int)all.size(); i++)
		signals.AppendMenu(MF_STRING, FirstSignal + i, std::format(L"SIG{} ({})\t{}", all[i].Name, all[i].Number, all[i].Description).c_str());
	menu.AppendMenu(MF_POPUP | (process ? 0 : MF_GRAYED), signals.Detach(), L"Send Si&gnal");
	menu.AppendMenu(MF_STRING | (process ? 0 : MF_GRAYED), Renice, std::format(L"Re&nice... ({})", row.Process.Nice).c_str());
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, Copy, L"&Copy\tCtrl+C");
	menu.AppendMenu(MF_STRING | (!row.IsDistro && !row.IsThread && !row.Process.CommandLine.empty() ? 0 : MF_GRAYED), CopyCommandLine, L"Copy Command &Line");
	// the row may be gone after the menu (refreshes go on): copied first
	Row copy = row;
	auto cmd = ::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, m_hWnd, nullptr);
	if (cmd >= FirstSignal && cmd < FirstSignal + (int)all.size()) {
		auto& sig = all[cmd - FirstSignal];
		Signal(copy, sig.Name, std::format(L"Send SIG{} to", sig.Name).c_str());
		return;
	}
	switch (cmd) {
		case Properties:
		{
			BOOL handled;
			OnProperties(0, ID_VIEW_PROPERTIES, nullptr, handled);
			break;
		}
		case Terminate: Signal(copy, L"TERM", L"Terminate"); break;
		case Kill: Signal(copy, L"KILL", L"Kill"); break;
		case Suspend: Signal(copy, L"STOP", L"Suspend", false); break;
		case Resume: Signal(copy, L"CONT", L"Resume", false); break;
		case Renice: this->Renice(copy); break;
		case Copy:
		{
			BOOL handled;
			OnCopy(0, 0, nullptr, handled);
			break;
		}
		case CopyCommandLine: ClipboardHelper::CopyText(m_hWnd, copy.Process.CommandLine.c_str()); break;
	}
}

LRESULT CWslView::OnDoubleClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	// the tree relays its list's double click as its own
	if (hdr->hwndFrom != m_Tree) {
		bHandled = FALSE;
		return 0;
	}
	// the commands are in ALT_MSG_MAP(1), which only the frame routes to
	BOOL handled;
	if (reinterpret_cast<NMITEMACTIVATE*>(hdr)->iItem >= 0)
		OnProperties(0, ID_VIEW_PROPERTIES, nullptr, handled);
	return 0;
}

LRESULT CWslView::OnProperties(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto row = GetSelectedRow();
	if (!row || row->Exited)
		return 0;
	if (row->IsDistro) {
		WslDistroProperties props;
		props.Distro = row->Info;
		props.Running = row->Running;
		props.Processes = row->Processes;
		props.Threads = row->Threads;
		props.View = m_hWnd;
		props.UpdateInterval = AppSettings::Get().UpdateInterval();
		if (auto it = m_History.find(row->Distro); it != m_History.end())
			props.History = it->second;
		ShowWslDistroProperties(std::move(props));
		return 0;
	}
	// a thread's row: its process
	if (row->IsThread) {
		if (!row->Parent)
			return 0;
		auto it = m_Processes.find(*row->Parent);
		if (it == m_Processes.end() || it->second.Exited)
			return 0;
		row = &it->second;
	}
	WslProcessProperties props;
	props.Distro = row->Distro;
	props.Process = row->Process;
	props.StartTime = row->StartTime;
	if (auto m = m_Monitors.find(row->Distro); m != m_Monitors.end())
		props.ClockTicks = m->second.System.ClockTicks;
	if (row->Parent)
		if (auto parent = m_Processes.find(*row->Parent); parent != m_Processes.end())
			props.ParentName = parent->second.Process.Name;
	// the lower pane's columns as they are now
	m_Pane.SaveColumns();
	auto& settings = AppSettings::Get();
	props.FileColumns = settings.WslFileColumns();
	props.ModuleColumns = settings.WslModuleColumns();
	props.ThreadColumns = settings.WslThreadColumns();
	props.EnvironmentColumns = settings.WslEnvironmentColumns();
	props.MemoryColumns = settings.WslMemoryColumns();
	props.NetworkColumns = settings.WslNetworkColumns();
	props.LimitsColumns = settings.WslLimitsColumns();
	props.UpdateInterval = settings.UpdateInterval();
	ShowWslProcessProperties(std::move(props));
	return 0;
}

void CWslView::Signal(Row const& row, PCWSTR signal, PCWSTR verb, bool confirm) {
	auto& p = row.Process;
	auto text = std::format(L"{} {} (PID {}) in {}?{}", verb, p.Name, p.Pid, row.Distro,
		p.Pid == 1 ? L"\n\nIt's the distribution's init: the distribution may stop." : L"");
	if (confirm && AtlMessageBox(m_hWnd, text.c_str(), IDR_MAINFRAME, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
		return;
	CWaitCursor wait;
	std::wstring error;
	if (!WslDistros::Signal(row.Distro, p.Pid, signal, error))
		AtlMessageBox(m_hWnd, std::format(L"{} {} (PID {}) failed: {}", verb, p.Name, p.Pid, error).c_str(), IDR_MAINFRAME, MB_ICONERROR);
}

void CWslView::Renice(Row const& row) {
	auto& p = row.Process;
	CWslReniceDlg dlg(std::format(L"{} (PID {}) in {}, now {}:", p.Name, p.Pid, row.Distro, p.Nice), p.Nice);
	if (dlg.DoModal(m_hWnd) != IDOK || dlg.GetNice() == p.Nice)
		return;
	CWaitCursor wait;
	std::wstring error;
	if (!WslDistros::Renice(row.Distro, p.Pid, dlg.GetNice(), error))
		AtlMessageBox(m_hWnd, std::format(L"Renice {} (PID {}) failed: {}", p.Name, p.Pid, error).c_str(), IDR_MAINFRAME, MB_ICONERROR);
}

LRESULT CWslView::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (m_LowerPane && m_Pane.HasFocus()) {
		m_Pane.Copy();
		return 0;
	}
	auto row = GetSelectedRow();
	if (!row)
		return 0;
	std::wstring text;
	for (auto& column : GetShownColumns()) {
		if (!text.empty())
			text += L'\t';
		text += GetColumnText(*row, (Column)column.Id);
	}
	ClipboardHelper::CopyText(m_hWnd, text.c_str());
	return 0;
}

std::vector<ColumnLayout::ShownColumn> CWslView::GetShownColumns() const {
	int count = (int)m_Columns.size();
	std::vector<int> order(count);
	m_Tree.GetHeader().GetOrderArray(count, order.data());
	std::vector<ColumnLayout::ShownColumn> columns;
	auto dpi = DpiHelper::GetDpi(m_Tree);
	for (int index : order)
		columns.push_back({ (int)m_Columns[index], DpiHelper::Scale(m_Tree.GetColumnWidth(index), USER_DEFAULT_SCREEN_DPI, dpi) });
	return columns;
}

void CWslView::SetColumns(std::vector<ColumnLayout::ShownColumn> const& columns) {
	m_Tree.SetSortColumn(-1, 0);
	while (m_Tree.GetColumnCount() > 1)
		m_Tree.DeleteColumn(m_Tree.GetColumnCount() - 1);
	m_Columns = { Column::Name };
	for (auto& c : columns)
		if ((Column)c.Id != Column::Name)
			m_Columns.push_back((Column)c.Id);
	for (int i = 0; i < (int)m_Columns.size(); i++) {
		auto& def = s_Columns[(int)m_Columns[i]];
		auto shown = std::ranges::find(columns, (int)m_Columns[i], &ColumnLayout::ShownColumn::Id);
		int width = DpiHelper::Scale(shown != columns.end() ? shown->Width : def.Width, m_Tree.m_hWnd);
		if (i == 0 && m_Tree.GetColumnCount() == 1)
			m_Tree.SetColumnWidth(0, width);
		else
			m_Tree.InsertColumn(i, def.Name, width, def.Format);
		m_Tree.SetColumnSortable(i, true);
	}
	std::vector<int> order;
	for (auto& c : columns)
		order.push_back((int)(std::ranges::find(m_Columns, (Column)c.Id) - m_Columns.begin()));
	m_Tree.GetHeader().SetOrderArray((int)order.size(), order.data());
	auto sorted = std::ranges::find(m_Columns, (Column)m_SortColumn);
	if (m_SortColumn >= 0 && sorted != m_Columns.end())
		m_Tree.SetSortColumn((int)(sorted - m_Columns.begin()), m_SortAscending ? 1 : -1);
	else
		m_SortColumn = -1;
	m_Tree.Invalidate();
}

void CWslView::SaveColumns() const {
	auto& settings = AppSettings::Get();
	settings.WslColumns(ColumnLayout::Format(GetShownColumns(), s_Columns));
	settings.Save();
}

LRESULT CWslView::OnSelectColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto columns = ColumnLayout::Select(m_hWnd, GetShownColumns(), s_Columns)) {
		SetColumns(*columns);
		SaveColumns();
	}
	return 0;
}

LRESULT CWslView::OnHideColumn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (m_MenuColumn < 0 || s_Columns[m_MenuColumn].Mandatory)
		return 0;
	auto columns = GetShownColumns();
	std::erase_if(columns, [&](auto& c) { return c.Id == m_MenuColumn; });
	m_MenuColumn = -1;
	SetColumns(columns);
	SaveColumns();
	return 0;
}

LRESULT CWslView::OnResetColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto columns = ColumnLayout::Parse(L"", s_Columns);
	m_MenuColumn = -1;
	SetColumns(columns);
	SaveColumns();
	return 0;
}
