#include "pch.h"
#include "ThreadsView.h"
#include "ProcessInfoEx.h"
#include "AppSettings.h"
#include "FormatHelper.h"
#include "Highlight.h"
#include "ListExport.h"
#include <ClipboardHelper.h>
#include <DpiHelper.h>
#include <WinSys/SecurityHelper.h>
#include <ToolbarHelper.h>

using namespace WinSys;

namespace {
	// in CThreadsView::Column order; the keys are stored in the ThreadsViewColumns setting (widths at 96 DPI). Shown at
	// first: the snapshot's values, and the service and start address (read for the rows painted)
	const ColumnLayout::ColumnDef s_Columns[] = {
		{ L"Process", L"Process", 170, LVCFMT_LEFT, true },
		{ L"PID", L"Pid", 70, LVCFMT_RIGHT, true },
		{ L"TID", L"Id", 70, LVCFMT_RIGHT, true, true },
		{ L"CPU (%)", L"CPU", 70, LVCFMT_RIGHT, true },
		{ L"CPU Time", L"CpuTime", 100, LVCFMT_RIGHT, true },
		{ L"Kernel Time", L"KernelTime", 100, LVCFMT_RIGHT, false },
		{ L"User Time", L"UserTime", 100, LVCFMT_RIGHT, false },
		{ L"Cycles", L"Cycles", 130, LVCFMT_RIGHT, false },
		{ L"Cycles Delta", L"CyclesDelta", 110, LVCFMT_RIGHT, false },
		{ L"State", L"State", 90, LVCFMT_LEFT, true },
		{ L"Wait Reason", L"WaitReason", 120, LVCFMT_LEFT, true },
		{ L"Priority", L"Priority", 60, LVCFMT_RIGHT, true },
		{ L"Base Pri", L"BasePriority", 80, LVCFMT_RIGHT, true },
		{ L"Ideal CPU", L"IdealCpu", 70, LVCFMT_RIGHT, false },
		{ L"I/O Pri", L"IoPriority", 80, LVCFMT_LEFT, false },
		{ L"Memory Pri", L"MemoryPriority", 100, LVCFMT_RIGHT, false },
		{ L"Ctx Switches", L"ContextSwitches", 110, LVCFMT_RIGHT, false },
		{ L"Ctx Switch Delta", L"ContextSwitchDelta", 120, LVCFMT_RIGHT, true },
		{ L"Service", L"Service", 140, LVCFMT_LEFT, true },
		{ L"Start Address", L"StartAddress", 260, LVCFMT_LEFT, true },	// its symbol, once resolved
		{ L"Created", L"Created", 150, LVCFMT_LEFT, true },
		{ L"COM Apartment", L"ComApartment", 110, LVCFMT_LEFT, false },
		{ L"CPU History", L"CpuHistory", 90, LVCFMT_LEFT, false },
	};

	// beside the filter, as the Users tab's Group by Account
	const ToolBarButtonInfo s_HideButtons[] = {
		{ ID_THREADS_HIDEIDLE, IDI_PAUSE, BTNS_CHECK | BTNS_AUTOSIZE, L"Hide Idle Threads" },
		{ ID_THREADS_HIDEIDLEPROCESS, IDI_PROCESS_HIDE, BTNS_CHECK | BTNS_AUTOSIZE, L"Hide Idle Process" },
		{ ID_THREADS_GROUPBYPROCESS, IDI_TREE, BTNS_CHECK | BTNS_AUTOSIZE, L"Group by Process" },
	};
	const int HideButtonImageSize = 16;	// at 96 DPI

	std::unique_ptr<Thread> OpenThread(uint32_t tid) {
		// limited access is all a protected process's threads allow; the I/O and memory priorities need more
		if (auto thread = Thread::OpenById(tid, ThreadAccessMask::QueryInformation))
			return thread;
		return Thread::OpenById(tid, ThreadAccessMask::QueryLimitedInformation);
	}
}

LRESULT CThreadsView::OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	CreateSimpleReBar(ATL_SIMPLE_REBAR_NOBORDER_STYLE);
	m_hWndClient = m_List.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
		LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS);
	// subitem images: the state's in the leftmost column, the process's icon in its column
	m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP | LVS_EX_INFOTIP | LVS_EX_SUBITEMIMAGES);
	m_List.SetImageList(Frame()->GetImageList(), LVSIL_SMALL);
	SuspendHookWhilePainting(m_List);

	static_assert(_countof(s_Columns) == (int)Column::_Count);
	SetColumns(ColumnLayout::Parse(AppSettings::Get().ThreadsViewColumns(), s_Columns));
	m_CellGraphs.SetDataCallback([this](GraphCtrl::CellRef const& cell, GraphCtrl::CellData& data) {
		if (cell.Item >= m_Rows.size())
			return false;
		auto state = m_Rows[cell.Item]->State;
		return state && CpuHistory::GetData(state->CpuHistory, data);
	});
	m_CellGraphs.EnableTooltips(m_List);

	m_Filter.Create(m_hWndToolBar, IDC_VIEW_FILTER, 280, L"Process, PID, TID, state or wait reason (Ctrl+F)", m_List, [this](auto&) {
		ShowRows(GetSelectedKey());
		UpdateStatus();
		});
	AddSimpleReBarBand(m_Filter.GetHwnd(), nullptr, FALSE, m_Filter.GetWidth());
	m_HideBar = ToolbarHelper::CreateAndInitToolBar(m_hWndToolBar, s_HideButtons, _countof(s_HideButtons), HideButtonImageSize);
	m_HideBarFont.Apply(m_HideBar);
	AddSimpleReBarBand(m_HideBar, nullptr, FALSE);
	// two bands would get grippers; the filter keeps its width, the buttons' band takes the rest of the row
	CReBarCtrl rebar(m_hWndToolBar);
	for (UINT i = 0; i < rebar.GetBandCount(); i++) {
		REBARBANDINFO band{ sizeof(band), RBBIM_STYLE | RBBIM_CHILD | RBBIM_CHILDSIZE };
		rebar.GetBandInfo(i, &band);
		band.fStyle |= RBBS_NOGRIPPER;
		band.fMask = RBBIM_STYLE;
		if (band.hwndChild == m_Filter.GetHwnd()) {
			band.fMask |= RBBIM_CHILDSIZE;
			band.cxMinChild = m_Filter.GetWidth();
		}
		rebar.SetBandInfo(i, &band);
	}
	LayoutHideBar();
	auto& settings = AppSettings::Get();
	m_HideIdle = settings.ThreadsHideIdle() != 0;
	m_HideIdleProcess = settings.ThreadsHideIdleProcess() != 0;
	m_GroupByProcess = settings.ThreadsGroupByProcess() != 0;
	UpdateHideChecks();
	return 0;
}

void CThreadsView::OnDpiChanged(UINT /*dpi*/) {
	// the frame's image list has the new DPI's size: the rows take its height
	m_List.SetImageList(Frame()->GetImageList(), LVSIL_SMALL);
	LayoutHideBar();
}

void CThreadsView::UpdateLayout(BOOL resizeBars) {
	CViewBase::UpdateLayout(resizeBars);
	// the rebar gives a row's extra width to its first band: the buttons' band takes it, the filter keeps its width
	if (m_HideBar) {
		CReBarCtrl rebar(m_hWndToolBar);
		rebar.MaximizeBand(rebar.GetBandCount() - 1, FALSE);
	}
}

void CThreadsView::LayoutHideBar() {
	ToolbarHelper::UpdateToolBarImages(m_HideBar, s_HideButtons, _countof(s_HideButtons), HideButtonImageSize);
	m_HideBarFont.Apply(m_HideBar);
	// its band: the buttons' height, the width to the last one's end
	CReBarCtrl rebar(m_hWndToolBar);
	for (UINT i = 0; i < rebar.GetBandCount(); i++) {
		REBARBANDINFO band{ sizeof(band), RBBIM_CHILD };
		if (rebar.GetBandInfo(i, &band) && band.hwndChild == m_HideBar) {
			CRect rc;
			m_HideBar.GetItemRect(m_HideBar.GetButtonCount() - 1, &rc);
			band.fMask = RBBIM_CHILDSIZE | RBBIM_IDEALSIZE;
			band.cxMinChild = band.cxIdeal = rc.right;
			band.cyMinChild = rc.Height();
			rebar.SetBandInfo(i, &band);
			break;
		}
	}
}

void CThreadsView::UpdateHideChecks() {
	m_HideBar.CheckButton(ID_THREADS_HIDEIDLE, m_HideIdle);
	m_HideBar.CheckButton(ID_THREADS_HIDEIDLEPROCESS, m_HideIdleProcess);
	m_HideBar.CheckButton(ID_THREADS_GROUPBYPROCESS, m_GroupByProcess);
	auto& ui = Frame()->GetUI();
	ui.UISetCheck(ID_THREADS_HIDEIDLE, m_HideIdle);
	ui.UISetCheck(ID_THREADS_HIDEIDLEPROCESS, m_HideIdleProcess);
	ui.UISetCheck(ID_THREADS_GROUPBYPROCESS, m_GroupByProcess);
}

LRESULT CThreadsView::OnGroupByProcess(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto selected = GetSelected();
	// a process row selected: its first thread's key isn't known here, so the selection goes
	auto key = selected && !selected->Group ? selected->Key : ProcessOrThreadKey{};
	m_GroupByProcess = !m_GroupByProcess;
	auto& settings = AppSettings::Get();
	settings.ThreadsGroupByProcess(m_GroupByProcess);
	settings.Save();
	UpdateHideChecks();
	ShowRows(key);
	// a thread whose process is collapsed: its process row
	if (m_GroupByProcess && selected && !selected->Group && !GetSelected())
		SelectRow({ selected->State->ProcessCreated, selected->State->Pid | GroupBit });
	UpdateStatus();
	return 0;
}

LRESULT CThreadsView::OnExpandAll(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (!m_GroupByProcess)
		return 0;
	if (wID == ID_THREADS_EXPANDALL)
		for (auto& group : m_Groups)
			m_Expanded.insert(ProcessKey(*group.State));
	else
		m_Expanded.clear();
	Reflow();
	return 0;
}

LRESULT CThreadsView::OnToggleGroup(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto row = GetSelected(); row && row->Group)
		SetExpanded(*row, !IsExpanded(*row));
	return 0;
}

LRESULT CThreadsView::OnListKeyDown(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	auto kd = reinterpret_cast<NMLVKEYDOWN*>(hdr);
	auto row = GetSelected();
	if (hdr->hwndFrom != m_List || !m_GroupByProcess || !row || (::GetKeyState(VK_CONTROL) & 0x8000)) {
		bHandled = FALSE;
		return 0;
	}
	switch (kd->wVKey) {
		case VK_RIGHT:
			if (row->Group && !IsExpanded(*row))
				SetExpanded(*row, true);
			break;
		case VK_LEFT:
			if (row->Group) {
				if (IsExpanded(*row))
					SetExpanded(*row, false);
			}
			else {
				// to the thread's process row
				SelectRow({ row->State->ProcessCreated, row->State->Pid | GroupBit });
				if (int index = m_List.GetSelectedIndex(); index >= 0)
					m_List.EnsureVisible(index, FALSE);
			}
			break;
		case VK_RETURN:
			if (row->Group)
				SetExpanded(*row, !IsExpanded(*row));
			break;
		default:
			bHandled = FALSE;
	}
	return 0;
}

bool CThreadsView::IsExpanded(Row const& group) const {
	return !m_Filter.GetText().empty() || m_Expanded.contains(ProcessKey(*group.State));
}

void CThreadsView::SetExpanded(Row const& group, bool expanded) {
	if (expanded)
		m_Expanded.insert(ProcessKey(*group.State));
	else
		m_Expanded.erase(ProcessKey(*group.State));
	Reflow();
}

void CThreadsView::Reflow() {
	auto row = GetSelected();
	auto key = row ? row->Key : ProcessOrThreadKey{};
	ProcessOrThreadKey group{};
	if (row && !row->Group)
		group = { row->State->ProcessCreated, row->State->Pid | GroupBit };
	Flatten();
	m_List.SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL);
	SelectRow(std::ranges::any_of(m_Rows, [&](auto r) { return r->Key == key; }) ? key : group);
	if (int index = m_List.GetSelectedIndex(); index >= 0)
		m_List.EnsureVisible(index, FALSE);
	m_List.Invalidate();
	UpdateStatus();
}

void CThreadsView::BuildGroups(std::vector<Row const*> const& threads) {
	m_Groups.clear();
	m_GroupThreads.clear();
	m_GroupOrder.clear();
	// in the snapshot's order of the processes
	std::unordered_map<ProcessOrThreadKey, size_t> index;
	for (auto row : threads) {
		auto [it, added] = index.try_emplace(ProcessKey(*row->State), m_GroupThreads.size());
		if (added)
			m_GroupThreads.emplace_back();
		m_GroupThreads[it->second].push_back(row);
	}
	// sized once: m_Rows points into it
	m_Groups.resize(m_GroupThreads.size());
	for (auto& [key, i] : index) {
		auto& list = m_GroupThreads[i];
		auto& state = m_GroupStates[key];
		if (!state) {
			auto& first = *list.front()->State;
			state = std::make_unique<ThreadState>();
			state->Pid = first.Pid;
			state->ProcessCreated = first.ProcessCreated;
			state->ProcessName = first.ProcessName;
			state->ImagePath = first.ImagePath;
		}
		auto& group = m_Groups[i];
		group.Group = true;
		group.State = state.get();
		group.Key = { key.Created, key.Id | GroupBit };
		group.Threads = (uint32_t)list.size();
		group.New = group.Exited = true;
		group.ContextSwitchDelta = -1;
		for (auto t : list) {
			group.KernelTime += t->KernelTime;
			group.UserTime += t->UserTime;
			group.ContextSwitches += t->ContextSwitches;
			if (t->CPU >= 0)
				group.CPU = (std::max)(group.CPU, 0) + t->CPU;
			if (t->CpuTimeDelta >= 0)
				group.CpuTimeDelta = (std::max)(group.CpuTimeDelta, (int64_t)0) + t->CpuTimeDelta;
			if (t->ContextSwitchDelta >= 0)
				group.ContextSwitchDelta = (std::max)(group.ContextSwitchDelta, (int64_t)0) + t->ContextSwitchDelta;
			// highlighted as new or exited when all its threads are
			group.New &= t->New;
			group.Exited &= t->Exited;
		}
	}
	std::erase_if(m_GroupStates, [&](auto const& e) { return !index.contains(e.first); });
	for (size_t i = 0; i < m_Groups.size(); i++)
		m_GroupOrder.push_back(i);
}

void CThreadsView::Flatten() {
	m_Rows.clear();
	for (auto i : m_GroupOrder) {
		auto& group = m_Groups[i];
		m_Rows.push_back(&group);
		if (IsExpanded(group))
			m_Rows.insert(m_Rows.end(), m_GroupThreads[i].begin(), m_GroupThreads[i].end());
	}
}

LRESULT CThreadsView::OnHide(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto& settings = AppSettings::Get();
	if (wID == ID_THREADS_HIDEIDLE) {
		m_HideIdle = !m_HideIdle;
		settings.ThreadsHideIdle(m_HideIdle);
	}
	else {
		m_HideIdleProcess = !m_HideIdleProcess;
		settings.ThreadsHideIdleProcess(m_HideIdleProcess);
	}
	settings.Save();
	UpdateHideChecks();
	ShowRows(GetSelectedKey());
	UpdateStatus();
	return 0;
}

bool CThreadsView::IsIdle(Row const& row) {
	// new and exited threads show, as they're highlighted
	return !row.New && !row.Exited && row.CpuTimeDelta == 0 && row.ContextSwitchDelta == 0;
}

LRESULT CThreadsView::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	SaveColumns();
	m_CellGraphs.DisableTooltips();
	bHandled = FALSE;
	return 0;
}

void CThreadsView::OnActivate(bool active) {
	auto& ui = Frame()->GetUI();
	ui.UIEnable(ID_VIEW_SELECTCOLUMNS, active);
	// View > Hide Idle Threads, Hide the Idle Process
	ui.UIEnable(ID_THREADS_HIDEIDLE, active);
	ui.UIEnable(ID_THREADS_HIDEIDLEPROCESS, active);
	ui.UIEnable(ID_THREADS_GROUPBYPROCESS, active);
	if (active)
		UpdateHideChecks();
	m_Active = active;
	if (active) {
		// taken only while active: the rates start again
		m_PrevTime = {};
		for (auto& [key, state] : m_States)
			state->Known = false;
		Update();
		m_List.SetFocus();
	}
	else
		Frame()->SetStatusText(0, L"");
}

void CThreadsView::OnRefresh(bool active) {
	if (active)
		Update();
}

void CThreadsView::OnFontChanged(HFONT font) {
	m_List.SetFont(font);
	m_Filter.SetFont(font);
	// the bar's buttons and band (and the filter's) take the font's size
	m_HideBarFont.SetUserFont(font);
	LayoutHideBar();
	UpdateLayout();
}

void CThreadsView::OnFrameIdle() {
	auto row = GetSelected();
	Frame()->GetUI().UIEnable(ID_KILL, m_Active && row && !row->Exited && !row->Group && ThreadCommands::CanControl(row->State->Pid));
}

bool CThreadsView::IsShown(Column column) const {
	return std::ranges::any_of(GetShownColumns(), [&](auto& c) { return (Column)c.Id == column; });
}

void CThreadsView::Update() {
	auto selected = GetSelectedKey();
	auto& pm = Frame()->GetProcessManager();
	LARGE_INTEGER now;
	::QueryPerformanceCounter(&now);
	static const int64_t frequency = [] { LARGE_INTEGER f; ::QueryPerformanceFrequency(&f); return f.QuadPart; }();
	static const int processors = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
	// in 100 ns units, like the CPU times
	int64_t elapsed = m_PrevTime.QuadPart ? (now.QuadPart - m_PrevTime.QuadPart) * 10000000 / frequency : 0;
	m_Refresh++;
	m_ShowCom = IsShown(Column::ComApartment);
	bool history = IsShown(Column::CpuHistory);
	auto newTicks = Highlight::NewTicks();

	m_Rows.clear();
	m_All.clear();
	m_ByProcess.clear();
	decltype(m_States) current;
	current.reserve(m_States.size() + 256);
	auto processes = pm.GetProcesses();
	m_ProcessCount = processes.size();
	size_t threadCount = 0;
	for (auto& p : processes)
		if (p->NativeInfo)
			threadCount += p->NativeInfo->NumberOfThreads;
	m_All.reserve(threadCount + m_Exited.size());

	for (auto& p : processes) {
		auto info = p->NativeInfo;
		if (!info)
			continue;
		// the snapshot is SystemExtendedProcessInformation (or Full): the threads follow the process entry
		auto threads = reinterpret_cast<SYSTEM_EXTENDED_THREAD_INFORMATION const*>(info->Threads);
		for (ULONG i = 0; i < info->NumberOfThreads; i++) {
			auto& ext = threads[i];
			auto& t = ext.ThreadInfo;
			Row row;
			row.Key = { t.CreateTime.QuadPart, HandleToULong(t.ClientId.UniqueThread) };
			// the Idle process's threads, one a processor, all have ID 0 and no creation time: told apart by the processor
			if (p->Id == 0)
				row.Key.Created = -(int64_t)(i + 1);
			row.KernelTime = t.KernelTime.QuadPart;
			row.UserTime = t.UserTime.QuadPart;
			row.RunState = t.ThreadState;
			row.WaitReason = t.WaitReason;
			row.Priority = t.Priority;
			row.BasePriority = t.BasePriority;
			row.ContextSwitches = t.ContextSwitches;
			// the address the thread was created with; StartAddress is the common user-mode thunk
			row.StartAddress = ext.Win32StartAddress ? ext.Win32StartAddress : t.StartAddress;

			std::unique_ptr<ThreadState> state;
			if (auto it = m_States.find(row.Key); it != m_States.end()) {
				state = std::move(it->second);
				m_States.erase(it);
			}
			else {
				state = std::make_unique<ThreadState>();
				state->Pid = p->Id;
				state->ProcessCreated = p->Key.Created;
				state->ProcessName = p->GetImageName();
				state->ImagePath = p->GetImagePath();
				// the first refresh's threads are all new to the tab, not created
				if (m_PrevTime.QuadPart)
					state->NewTicks = newTicks;
			}
			if (state->NewTicks > 0) {
				row.New = true;
				state->NewTicks--;
			}
			auto cpuTime = row.KernelTime + row.UserTime;
			if (state->Known && elapsed > 0) {
				row.CPU = (int32_t)((cpuTime - state->CpuTime) * 1000000 / elapsed / processors);
				row.CpuTimeDelta = cpuTime - state->CpuTime;
				row.ContextSwitchDelta = row.ContextSwitches - state->ContextSwitches;
			}
			state->CpuTime = cpuTime;
			state->ContextSwitches = row.ContextSwitches;
			state->Known = true;
			CpuHistory::Update(state->CpuHistory, row.CPU, history, CpuHistory::Scale::Processor);
			auto [it, added] = current.emplace(row.Key, std::move(state));
			if (!added)
				continue;	// the same key twice (not seen): the first is kept
			row.State = it->second.get();
			row.State->Last = row;
			m_All.push_back(row);
		}
	}

	// the threads that exited since the last refresh join those still shown, as they were; their handles close when they go
	auto exitedTicks = Highlight::ExitedTicks();
	for (auto& [key, state] : m_States) {
		state->ExitedTicks = exitedTicks;
		m_Exited.insert_or_assign(key, std::move(state));
	}
	std::erase_if(m_Exited, [](auto const& e) { return e.second->ExitedTicks <= 0; });
	for (auto& [key, state] : m_Exited) {
		auto row = state->Last;
		row.New = false;
		row.Exited = true;
		row.State = state.get();
		m_All.push_back(row);
		state->ExitedTicks--;
	}
	m_States = std::move(current);

	// the handles not needed for a while close (an open handle keeps an exited thread's object alive), and the processes
	// that are gone go
	auto tick = ::GetTickCount64();
	for (auto& [key, state] : m_States)
		if (state->Handle && tick - state->LastUsed > HandleIdle) {
			state->Handle.reset();
			state->HandleTried = false;
		}
	for (auto& p : processes)
		if (auto it = m_Processes.find(p->Key); it != m_Processes.end())
			it->second.SeenRefresh = m_Refresh;
	std::erase_if(m_Processes, [&](auto const& e) { return e.second.SeenRefresh != m_Refresh; });
	// the processes that are gone are forgotten as expanded
	if (!m_Expanded.empty()) {
		std::unordered_set<ProcessOrThreadKey> running;
		for (auto& p : processes)
			running.insert(p->Key);
		std::erase_if(m_Expanded, [&](auto const& key) { return !running.contains(key); });
	}
	if (m_ShowCom)
		for (auto& row : m_All)
			if (!row.Exited)
				m_ByProcess[{ row.State->ProcessCreated, row.State->Pid }].push_back(&row);
	m_PrevTime = now;

	ShowRows(selected);
	// the process rows' totals, once a refresh (ShowRows makes the rows again as the filter changes)
	for (auto& group : m_Groups)
		CpuHistory::Update(group.State->CpuHistory, group.CPU, history, CpuHistory::Scale::Machine);
	UpdateStatus();
}

bool CThreadsView::NeedsHandle(Column column) {
	switch (column) {
		case Column::Cycles: case Column::CyclesDelta: case Column::IdealCpu: case Column::IoPriority: case Column::MemoryPriority:
		case Column::Service: case Column::StartAddress: case Column::ComApartment:
			return true;
	}
	return false;
}

CThreadsView::ProcessState* CThreadsView::GetProcess(ThreadState const& state) const {
	WinSys::ProcessOrThreadKey key{ state.ProcessCreated, state.Pid };
	auto [it, added] = m_Processes.try_emplace(key);
	auto& process = it->second;
	if (added) {
		process.SeenRefresh = m_Refresh;
		process.Handle.reset(::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, state.Pid));
		// the same ID may be another process by now
		FILETIME created, exited, kernel, user;
		if (process.Handle && (!::GetProcessTimes(process.Handle.get(), &created, &exited, &kernel, &user)
			|| (int64_t)ULARGE_INTEGER{ created.dwLowDateTime, created.dwHighDateTime }.QuadPart != state.ProcessCreated))
			process.Handle.reset();
		process.Wow64 = process.Handle && Thread::IsWow64(process.Handle.get());
	}
	return process.Handle ? &process : nullptr;
}

void CThreadsView::Read(Row const& row) const {
	auto& state = *row.State;
	if (row.Group || row.Exited || state.ReadRefresh == m_Refresh)
		return;
	bool consecutive = state.ReadRefresh && state.ReadRefresh == m_Refresh - 1;
	state.ReadRefresh = m_Refresh;
	state.LastUsed = ::GetTickCount64();
	if (!state.HandleTried) {
		state.HandleTried = true;
		state.Handle = OpenThread(row.Key.Id);
		// the ID may be another thread's by now
		if (state.Handle) {
			auto created = state.Handle->GetCreateTime();
			if (created && created != row.Key.Created)
				state.Handle.reset();
		}
	}
	if (!state.Handle)
		return;
	auto& thread = *state.Handle;
	state.IdealCpu = thread.GetIdealProcessor();
	state.IoPriority = thread.GetIoPriority();
	state.MemoryPriority = thread.GetMemoryPriority();
	auto cycles = thread.GetCycleTime();
	state.CyclesDelta = consecutive && cycles >= state.Cycles ? int64_t(cycles - state.Cycles) : -1;
	state.Cycles = cycles;
	if (!state.Service)
		state.Service = state.Pid > 4 ? thread.GetServiceNameByTag(state.Pid) : std::wstring();
	if (!row.StartAddress && !state.StartAddress)
		state.StartAddress = thread.GetStartAddress();
	if (m_ShowCom && state.Pid > 4) {
		if (auto process = GetProcess(state)) {
			if (!state.Teb)
				state.Teb = Thread::GetTebAddress(thread.Handle());
			state.Com = Thread::GetComFlags(process->Handle.get(), state.Teb, process->Wow64);
		}
	}
}

bool CThreadsView::HasMta(ThreadState const& state) const {
	auto process = GetProcess(state);
	if (!process)
		return false;
	if (process->MtaRefresh != m_Refresh) {
		process->MtaRefresh = m_Refresh;
		process->HasMta = false;
		if (auto it = m_ByProcess.find({ state.ProcessCreated, state.Pid }); it != m_ByProcess.end())
			for (auto row : it->second) {
				Read(*row);
				auto com = row->State->Com;
				if (com != ComFlags::Error && (com & ComFlags::MTA) == ComFlags::MTA) {
					process->HasMta = true;
					break;
				}
			}
	}
	return process->HasMta;
}

std::wstring CThreadsView::GetText(Row const& row, Column column) const {
	static const bool groups = ::GetActiveProcessorGroupCount() > 1;
	auto& state = *row.State;
	if (row.Group) {
		// a process's row: its threads' count and totals
		switch (column) {
			// the count beside the name (the TID column is narrow)
			case Column::Process: return std::format(L"{} ({})", state.ProcessName, row.Threads);
			case Column::Created: return state.ProcessCreated > 0 ? FormatHelper::FormatDateTime(state.ProcessCreated) : L"";
			case Column::Pid: case Column::CPU: case Column::CpuHistory: case Column::CpuTime: case Column::KernelTime:
			case Column::UserTime: case Column::ContextSwitches: case Column::ContextSwitchDelta:
				break;
			default:
				return L"";
		}
	}
	if (NeedsHandle(column))
		Read(row);
	bool handle = state.Handle != nullptr && !row.Exited;
	switch (column) {
		case Column::Process: return state.ProcessName;
		case Column::Pid: return std::to_wstring(state.Pid);
		case Column::Id: return std::to_wstring(row.Key.Id);
		case Column::CPU: case Column::CpuHistory: return row.CPU < 0 ? L"" : FormatHelper::FormatCpu(row.CPU);
		case Column::CpuTime: return FormatHelper::FormatTimeSpan(row.KernelTime + row.UserTime);
		case Column::KernelTime: return FormatHelper::FormatTimeSpan(row.KernelTime);
		case Column::UserTime: return FormatHelper::FormatTimeSpan(row.UserTime);
		case Column::Cycles: return handle ? FormatHelper::FormatNumber(state.Cycles) : L"";
		case Column::CyclesDelta: return handle && state.CyclesDelta > 0 ? FormatHelper::FormatNumber(state.CyclesDelta) : L"";
		case Column::State: return ThreadCommands::StateText(row.RunState);
		case Column::WaitReason: return row.RunState == 5 ? ThreadCommands::WaitReasonText(row.WaitReason) : L"";	// Waiting
		case Column::Priority: return std::to_wstring(row.Priority);
		case Column::BasePriority: return std::to_wstring(row.BasePriority);
		case Column::IdealCpu:
			if (!handle || state.IdealCpu.Number == 0xff)
				return L"";
			return groups ? std::format(L"{}:{}", state.IdealCpu.Group, state.IdealCpu.Number) : std::to_wstring(state.IdealCpu.Number);
		case Column::IoPriority: return handle ? FormatHelper::IoPriorityToString(state.IoPriority) : L"";
		case Column::MemoryPriority: return handle && state.MemoryPriority >= 0 ? std::to_wstring(state.MemoryPriority) : L"";
		case Column::ContextSwitches: return FormatHelper::FormatNumber(row.ContextSwitches);
		case Column::ContextSwitchDelta: return row.ContextSwitchDelta > 0 ? FormatHelper::FormatNumber(row.ContextSwitchDelta) : L"";
		case Column::Service: return state.Service.value_or(L"");
		case Column::StartAddress:
		{
			auto address = (ULONG_PTR)(row.StartAddress ? row.StartAddress : state.StartAddress.value_or(nullptr));
			if (!address)
				return L"";
			// the symbol once it's resolved (WM_SYMBOLS_RESOLVED repaints), else the address
			auto symbol = SymbolEngine::Get().Lookup(state.Pid, state.ProcessCreated, address, m_hWnd);
			return symbol && !symbol->empty() ? *symbol : FormatAddress(address);
		}
		case Column::Created: return row.Key.Created > 0 ? FormatHelper::FormatDateTime(row.Key.Created) : L"";
		case Column::ComApartment:
			if (row.Exited || state.Com == ComFlags::Error)
				return L"";
			return Thread::ComApartmentText(state.Com, HasMta(state));
	}
	return L"";
}

bool CThreadsView::Matches(Row const& row) const {
	// what's known without a query: a symbol lookup for every thread would load every process's symbols. Last, the
	// thread's service (its tag's), as a field named Service
	static constexpr Column columns[] = { Column::Process, Column::Pid, Column::Id, Column::State, Column::WaitReason };
	return m_Filter.GetQuery().Matches(std::size(columns) + 1,
		[](size_t i) { return std::wstring_view(i < std::size(columns) ? s_Columns[(int)columns[i]].Name : L"Service"); },
		[&](size_t i) { return i < std::size(columns) ? GetText(row, columns[i]) : row.State->Service ? *row.State->Service : L""; });
}

void CThreadsView::ShowRows(ProcessOrThreadKey const& selected) {
	m_Rows.clear();
	m_Hidden = 0;
	std::vector<Row const*> shown;
	for (auto& row : m_All) {
		if ((m_HideIdleProcess && row.State->Pid == 0) || (m_HideIdle && IsIdle(row))) {
			m_Hidden++;
			continue;
		}
		if (Matches(row))
			shown.push_back(&row);
	}
	if (m_GroupByProcess)
		BuildGroups(shown);
	else {
		m_Groups.clear();
		m_GroupThreads.clear();
		m_GroupOrder.clear();
		m_GroupStates.clear();
		m_Rows = std::move(shown);
	}
	// sorting grouped rows makes them again (DoSort)
	if (auto si = GetSortInfo(m_List))
		DoSort(si);
	else if (m_GroupByProcess)
		Flatten();
	m_List.SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
	SelectRow(selected);
	m_List.RedrawItems(m_List.GetTopIndex(), m_List.GetTopIndex() + m_List.GetCountPerPage());
}

CThreadsView::Row const* CThreadsView::GetSelected() const {
	int selected = m_List.GetSelectedIndex();
	return selected >= 0 && selected < (int)m_Rows.size() ? m_Rows[selected] : nullptr;
}

ProcessOrThreadKey CThreadsView::GetSelectedKey() const {
	auto row = GetSelected();
	return row ? row->Key : ProcessOrThreadKey{};
}

void CThreadsView::SelectRow(ProcessOrThreadKey const& key) {
	// the list view keeps the selection by index, which the new rows and sorting shift
	m_List.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	if (key.Id == 0 && key.Created == 0)
		return;
	auto it = std::ranges::find_if(m_Rows, [&](auto row) { return row->Key == key; });
	if (it != m_Rows.end())
		m_List.SetItemState((int)(it - m_Rows.begin()), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

void CThreadsView::UpdateStatus() {
	if (!m_Active)
		return;
	auto text = std::format(L"{} threads in {} processes", FormatHelper::FormatNumber((int64_t)m_States.size()), m_ProcessCount);
	if (m_Hidden)
		text += std::format(L"; {} hidden ({})", FormatHelper::FormatNumber((int64_t)m_Hidden),
			m_HideIdle && m_HideIdleProcess ? L"idle threads, the Idle process" : m_HideIdle ? L"idle threads" : L"the Idle process");
	if (m_GroupByProcess) {
		size_t threads = 0;
		for (auto& list : m_GroupThreads)
			threads += list.size();
		if (!m_Filter.GetText().empty() || m_Hidden)
			text += std::format(L"; {} shown", FormatHelper::FormatNumber((int64_t)threads));
		text += std::format(L"; grouped by process ({} shown, {} expanded)", m_Groups.size(),
			m_Filter.GetText().empty() ? std::ranges::count_if(m_Groups, [&](auto& g) { return IsExpanded(g); }) : (ptrdiff_t)m_Groups.size());
	}
	else if (!m_Filter.GetText().empty() || m_Hidden)
		text += std::format(L"; {} shown", FormatHelper::FormatNumber((int64_t)m_Rows.size()));
	if (!SecurityHelper::IsRunningElevated())
		text += L"; not elevated: other users' threads show the snapshot's values only";
	Frame()->SetStatusText(0, text.c_str());
}

CString CThreadsView::GetColumnText(HWND, int row, int col) const {
	if (row >= (int)m_Rows.size())
		return L"";
	auto& r = *m_Rows[row];
	auto text = GetText(r, GetColumnManager(m_List)->GetColumnTag<Column>(col));
	// grouped: the process rows' leftmost column shows whether they're expanded, their threads' is indented
	if (m_GroupByProcess && ColumnLayout::IsLeftmostColumn(m_List, col))
		text = (r.Group ? (IsExpanded(r) ? L"\u25BE " : L"\u25B8 ") : L"      ") + text;
	return text.c_str();
}

int CThreadsView::GetRowImage(HWND, int row, int col) const {
	if (row >= (int)m_Rows.size())
		return -1;
	auto& r = *m_Rows[row];
	auto column = GetColumnManager(m_List)->GetColumnTag<Column>(col);
	if (column == Column::Process)
		return Frame()->GetProcessIcon(r.State->ImagePath);
	if (r.Group || !ColumnLayout::IsLeftmostColumn(m_List, col))
		return -1;
	return Frame()->GetIconIndex(r.Exited ? IDI_KILL : ThreadCommands::StateIcon(r.RunState));
}

int CThreadsView::GetSaveColumnRange(HWND, int&) const {
	// the selection is kept by thread key (ShowRows, DoSort)
	return -1;
}

void CThreadsView::DoSort(SortInfo const* si) {
	auto selected = GetSelectedKey();
	auto column = GetColumnManager(m_List)->GetColumnTag<Column>(si->SortColumn);
	// by a handle's value: every row's read (once this refresh)
	if (NeedsHandle(column) && column != Column::StartAddress && column != Column::ComApartment) {
		for (auto row : m_Rows)
			Read(*row);
		for (auto& list : m_GroupThreads)
			for (auto row : list)
				Read(*row);
	}
	if (!m_GroupByProcess)
		SortRows(m_Rows, column, si->SortAscending);
	else {
		// the processes by their rows, then each one's threads
		std::vector<Row const*> groups;
		groups.reserve(m_Groups.size());
		for (auto& group : m_Groups)
			groups.push_back(&group);
		SortRows(groups, column, si->SortAscending);
		m_GroupOrder.clear();
		for (auto group : groups)
			m_GroupOrder.push_back(group - m_Groups.data());
		for (auto& list : m_GroupThreads)
			SortRows(list, column, si->SortAscending);
		Flatten();
		m_List.SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
	}
	SelectRow(selected);
}

void CThreadsView::SortRows(std::vector<Row const*>& rows, Column column, bool ascending) const {
	auto compare = [](auto const& a, auto const& b) { return a < b ? -1 : (b < a ? 1 : 0); };
	auto numeric = [&](Row const& r1, Row const& r2, int& result) {
		auto& s1 = *r1.State;
		auto& s2 = *r2.State;
		switch (column) {
			case Column::Pid: result = compare(s1.Pid, s2.Pid); return true;
			case Column::Id: result = compare(r1.Key.Id, r2.Key.Id); return true;
			case Column::CPU: case Column::CpuHistory: result = compare(r1.CPU, r2.CPU); return true;
			case Column::CpuTime: result = compare(r1.KernelTime + r1.UserTime, r2.KernelTime + r2.UserTime); return true;
			case Column::KernelTime: result = compare(r1.KernelTime, r2.KernelTime); return true;
			case Column::UserTime: result = compare(r1.UserTime, r2.UserTime); return true;
			case Column::Cycles: result = compare(s1.Cycles, s2.Cycles); return true;
			case Column::CyclesDelta: result = compare(s1.CyclesDelta, s2.CyclesDelta); return true;
			case Column::State: result = compare(r1.RunState, r2.RunState); return true;
			case Column::Priority: result = compare(r1.Priority, r2.Priority); return true;
			case Column::BasePriority: result = compare(r1.BasePriority, r2.BasePriority); return true;
			case Column::IdealCpu: result = compare(std::pair(s1.IdealCpu.Group, s1.IdealCpu.Number), std::pair(s2.IdealCpu.Group, s2.IdealCpu.Number)); return true;
			case Column::IoPriority: result = compare(s1.IoPriority, s2.IoPriority); return true;
			case Column::MemoryPriority: result = compare(s1.MemoryPriority, s2.MemoryPriority); return true;
			case Column::ContextSwitches: result = compare(r1.ContextSwitches, r2.ContextSwitches); return true;
			case Column::ContextSwitchDelta: result = compare(r1.ContextSwitchDelta, r2.ContextSwitchDelta); return true;
			// by the address, not the symbol (which would be looked up for every thread)
			case Column::StartAddress: result = compare((ULONG_PTR)r1.StartAddress, (ULONG_PTR)r2.StartAddress); return true;
			case Column::Created: result = compare(r1.Key.Created, r2.Key.Created); return true;
		}
		return false;
	};
	int probe;
	if (!rows.empty() && numeric(*rows[0], *rows[0], probe))
		std::ranges::stable_sort(rows, [&](Row const* r1, Row const* r2) {
			int result = 0;
			numeric(*r1, *r2, result);
			// ties by process, then thread ID, so equal values don't jump around
			if (result == 0)
				result = compare(std::pair(r1->State->Pid, r1->Key.Id), std::pair(r2->State->Pid, r2->Key.Id));
			return ascending ? result < 0 : result > 0;
			});
	else {
		// a text column: each row's text once
		std::vector<std::pair<std::wstring, Row const*>> texts;
		texts.reserve(rows.size());
		for (auto row : rows)
			texts.push_back({ GetText(*row, column), row });
		std::ranges::stable_sort(texts, [&](auto const& t1, auto const& t2) {
			int result = ::_wcsicmp(t1.first.c_str(), t2.first.c_str());
			if (result == 0)
				result = compare(std::pair(t1.second->State->Pid, t1.second->Key.Id), std::pair(t2.second->State->Pid, t2.second->Key.Id));
			return ascending ? result < 0 : result > 0;
			});
		for (size_t i = 0; i < texts.size(); i++)
			rows[i] = texts[i].second;
	}
}

ThreadCommands::Target CThreadsView::GetTarget(Row const& row) const {
	auto& state = *row.State;
	return { row.Key, state.Pid, state.ProcessCreated, state.ProcessName, ThreadCommands::IsSuspended(row.RunState, row.WaitReason) };
}

bool CThreadsView::OnRightClickList(HWND, int row, int, POINT const& pt) {
	if (row < 0 || row >= (int)m_Rows.size())
		return false;
	auto& r = *m_Rows[row];
	if (r.Group) {
		// a process's row
		CMenu menu;
		menu.CreatePopupMenu();
		bool filtered = !m_Filter.GetText().empty();	// every process expanded
		menu.AppendMenu(MF_STRING | (filtered ? MF_GRAYED : 0), ID_THREADS_TOGGLEGROUP, IsExpanded(r) ? L"&Collapse" : L"&Expand");
		menu.AppendMenu(MF_STRING | (filtered ? MF_GRAYED : 0), ID_THREADS_EXPANDALL, L"Expand &All");
		menu.AppendMenu(MF_STRING | (filtered ? MF_GRAYED : 0), ID_THREADS_COLLAPSEALL, L"C&ollapse All");
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING | (r.Exited ? MF_GRAYED : 0), ID_THREADS_GOTOPROCESS, L"&Go to Process");
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, ID_EDIT_COPY, L"&Copy\tCtrl+C");
		if (!filtered)
			menu.SetMenuDefaultItem(ID_THREADS_TOGGLEGROUP);
		Frame()->ShowContextMenu(menu, pt, TPM_RIGHTBUTTON);
		return true;
	}
	if (r.Exited)
		return false;
	Read(r);
	std::optional<ThreadPriorityLevel> current;
	if (r.State->Handle)
		current = r.State->Handle->GetPriority();
	CMenu menu;
	ThreadCommands::BuildMenu(menu, GetTarget(r), current, ID_EDIT_COPY, DpiHelper::SmallIconSize(m_hWnd));
	menu.InsertMenu(0, MF_BYPOSITION | MF_STRING, ID_THREADS_GOTOPROCESS, L"&Go to Process");
	menu.InsertMenu(1, MF_BYPOSITION | MF_SEPARATOR);
	menu.SetMenuDefaultItem(ID_THREAD_STACK);
	// commands land in the frame and are routed to this (the active) view
	Frame()->ShowContextMenu(menu, pt, TPM_RIGHTBUTTON);
	return true;
}

bool CThreadsView::OnDoubleClickList(HWND, int row, int, POINT const&) {
	if (row < 0 || row >= (int)m_Rows.size())
		return false;
	// a process's row expands or collapses
	if (m_Rows[row]->Group) {
		PostMessage(WM_COMMAND, ID_THREADS_TOGGLEGROUP);
		return true;
	}
	if (m_Rows[row]->Exited)
		return false;
	// posted, so the dialog doesn't run inside the list's mouse handling
	PostMessage(WM_COMMAND, ID_THREAD_STACK);
	return true;
}

LRESULT CThreadsView::OnThreadCommand(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto row = GetSelected(); row && !row->Exited && !row->Group)
		ThreadCommands::Execute(m_hWnd, wID, GetTarget(*row));
	return 0;
}

LRESULT CThreadsView::OnKill(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto row = GetSelected(); row && !row->Exited && !row->Group)
		ThreadCommands::Execute(m_hWnd, ID_THREAD_TERMINATE, GetTarget(*row));
	return 0;
}

LRESULT CThreadsView::OnGoToProcess(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto row = GetSelected())
		Frame()->GoToProcess(row->State->Pid);
	return 0;
}

LRESULT CThreadsView::OnSymbolsResolved(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	m_List.RedrawItems(m_List.GetTopIndex(), m_List.GetTopIndex() + m_List.GetCountPerPage());
	return 0;
}

LRESULT CThreadsView::OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
	if (hdr->hwndFrom != m_List) {
		bHandled = FALSE;
		return 0;
	}
	auto cd = reinterpret_cast<NMLVCUSTOMDRAW*>(hdr);
	auto stage = cd->nmcd.dwDrawStage;
	if (stage == CDDS_PREPAINT)
		return m_CellGraphs.CustomDraw(cd, CDRF_NOTIFYITEMDRAW);
	// the row's colors, again for each cell when the sparklines ask for the cells' stages
	if ((stage & ~CDDS_SUBITEM) == CDDS_ITEMPREPAINT) {
		auto index = (int)cd->nmcd.dwItemSpec;
		if (index >= 0 && index < (int)m_Rows.size()) {
			auto& row = *m_Rows[index];
			bool dark = WTLHelper::IsDarkMode();
			// the colors of new and exited processes in the process list
			if (row.Exited) {
				cd->clrTextBk = dark ? RGB(128, 0, 0) : RGB(255, 160, 160);
				cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
			}
			else if (row.New) {
				cd->clrTextBk = dark ? RGB(0, 96, 0) : RGB(160, 255, 160);
				cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
			}
			else if (row.Group)
				cd->clrTextBk = dark ? RGB(44, 52, 68) : RGB(228, 236, 248);
		}
	}
	// CPU History's sparklines over its cells
	return m_CellGraphs.CustomDraw(cd, CDRF_DODEFAULT);
}

LRESULT CThreadsView::OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_Filter.Changed();
	return 0;
}

LRESULT CThreadsView::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (int selected = m_List.GetSelectedIndex(); selected >= 0)
		ClipboardHelper::CopyText(m_hWnd, ListExport::RowText(m_List, selected).c_str());
	return 0;
}

LRESULT CThreadsView::OnFind(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	m_Filter.Focus();
	return 0;
}

std::vector<ColumnLayout::ShownColumn> CThreadsView::GetShownColumns() const {
	return ColumnLayout::GetShownColumns(m_List, GetColumnManager(m_List));
}

void CThreadsView::SetColumns(std::vector<ColumnLayout::ShownColumn> const& columns) {
	ClearSort(m_List.m_hWnd);
	ColumnLayout::SetColumns(GetColumnManager(m_List), columns, s_Columns);
	ConfigureCellGraphs();
}

void CThreadsView::ConfigureCellGraphs() {
	m_CellGraphs.ClearColumns();
	auto cm = GetColumnManager(m_List);
	for (int i = 0; i < cm->GetCount(); i++)
		if (cm->GetColumnTag<Column>(i) == Column::CpuHistory)
			CpuHistory::SetColumn(m_CellGraphs, i);
}

void CThreadsView::SaveColumns() const {
	auto& settings = AppSettings::Get();
	settings.ThreadsViewColumns(ColumnLayout::Format(GetShownColumns(), s_Columns));
	settings.Save();
}

LRESULT CThreadsView::OnSelectColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto columns = ColumnLayout::Select(m_hWnd, GetShownColumns(), s_Columns)) {
		SetColumns(*columns);
		SaveColumns();
		Update();
	}
	return 0;
}

LRESULT CThreadsView::OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
	// the header's WM_CONTEXTMENU, told from a row's by the position; the rows have their own menu (OnRightClickList)
	CPoint pt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
	auto column = ColumnLayout::HeaderColumnAt(m_List, GetColumnManager(m_List), pt);
	if (!column) {
		bHandled = FALSE;
		return 0;
	}
	m_MenuColumn = *column;
	CMenu menu;
	Frame()->ShowContextMenu(ColumnLayout::PrepareHeaderMenu(menu, m_MenuColumn, s_Columns), pt, TPM_RIGHTBUTTON);
	return 0;
}

LRESULT CThreadsView::OnHideColumn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (m_MenuColumn < 0 || s_Columns[m_MenuColumn].Mandatory)
		return 0;
	auto columns = GetShownColumns();
	std::erase_if(columns, [&](auto& c) { return c.Id == m_MenuColumn; });
	m_MenuColumn = -1;
	SetColumns(columns);
	SaveColumns();
	Update();
	return 0;
}

LRESULT CThreadsView::OnResetColumns(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto columns = ColumnLayout::Parse(L"", s_Columns);
	m_MenuColumn = -1;
	SetColumns(columns);
	SaveColumns();
	Update();
	return 0;
}

std::wstring CThreadsView::GetSelectionText() const {
	auto row = GetSelected();
	if (!row || !row->State)
		return {};
	auto& state = *row->State;
	if (row->Group)
		return std::format(L"{} ({}), {} threads", state.ProcessName, state.Pid, row->Threads);
	auto text = std::format(L"Thread {} in {} ({})", row->Key.Id, state.ProcessName, state.Pid);
	if (row->Exited)
		text += L", exited";
	return text;
}
