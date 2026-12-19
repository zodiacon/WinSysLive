#include "pch.h"
#include "WslDistroSheet.h"
#include "SheetThread.h"
#include "FormatHelper.h"
#include <WTLHelper.h>
#include <ClipboardHelper.h>
#include <DpiHelper.h>
#include <ListViewhelper.h>

using namespace WinSys;

//
// CWslDistroPage
//

CWslDistroPage::CWslDistroPage(WslDistroProperties const& props) : m_Props(props) {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"General";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_WSL);
}

LRESULT CWslDistroPage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	auto font = GetFont();
	m_List.Create(m_hWnd, IdList, 170);
	m_Status.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, IdStatus);
	m_Status.SetFont(font);
	m_Refresh.Create(m_hWnd, rcDefault, L"&Refresh", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdRefresh);
	m_Refresh.SetFont(font);
	m_Copy.Create(m_hWnd, rcDefault, L"&Copy All", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdCopy);
	m_Copy.SetFont(font);
	Read();
	// the page's WM_SIZE came before its controls were made
	CRect rc;
	GetClientRect(&rc);
	BOOL handled;
	OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
	return TRUE;
}

LRESULT CWslDistroPage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	if (!m_List)
		return 0;
	int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
	// the other pages' margins and buttons, in dialog units
	CRect units(7, 52, 14, 6);
	MapDialogRect(&units);
	int margin = units.left, bw = units.top, bh = units.right, gap = units.bottom;
	int y = cy - margin - bh;
	m_List.MoveWindow(margin, margin, (std::max)(0, cx - 2 * margin), (std::max)(0, y - gap - margin));
	m_List.FitValueColumn();
	int x = cx - margin - bw;
	m_Copy.MoveWindow(x, y, bw, bh);
	x -= bw + gap;
	m_Refresh.MoveWindow(x, y, bw, bh);
	m_Status.MoveWindow(margin, y, (std::max)(0, x - gap - margin), bh);
	return 0;
}

LRESULT CWslDistroPage::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	// a read in progress finishes (wsl.exe has a time limit); its answer finds no window and is dropped
	if (m_Reader.joinable())
		m_Reader.detach();
	bHandled = FALSE;
	return 0;
}

void CWslDistroPage::Read() {
	m_WslConfig = WslDistros::ReadWslConfig();
	m_ImageSize = 0;
	if (auto path = m_Props.Distro.DiskImagePath(); !path.empty()) {
		WIN32_FILE_ATTRIBUTE_DATA data;
		if (::GetFileAttributesEx(path.c_str(), GetFileExInfoStandard, &data))
			m_ImageSize = (uint64_t(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
	}
	if (m_Props.Running && !m_Reading) {
		m_Reading = true;
		m_Refresh.EnableWindow(FALSE);
		m_Status.SetWindowText(L"Reading the distribution...");
		if (m_Reader.joinable())
			m_Reader.join();
		m_Reader = std::jthread([hWnd = m_hWnd, name = m_Props.Distro.Name, uid = m_Props.Distro.DefaultUid] {
			auto result = std::make_unique<DetailsResult>();
			result->Ok = WslDistros::GetDetails(name, uid, result->Details, result->Error);
			if (::PostMessage(hWnd, WM_DETAILS, 0, reinterpret_cast<LPARAM>(result.get())))
				result.release();
			});
	}
	else if (!m_Props.Running)
		m_Status.SetWindowText(L"Not running: start it to see what's inside.");
	Fill();
}

LRESULT CWslDistroPage::OnDetails(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<DetailsResult> result(reinterpret_cast<DetailsResult*>(lParam));
	m_Reading = false;
	m_Refresh.EnableWindow();
	if (result->Ok) {
		m_Details = std::move(result->Details);
		m_Status.SetWindowText(L"");
	}
	else
		m_Status.SetWindowText((L"Can't read the distribution: " + result->Error.substr(0, result->Error.find(L'\r'))).c_str());
	Fill();
	return 0;
}

void CWslDistroPage::Fill() {
	auto& d = m_Props.Distro;
	std::vector<SectionRow> rows;
	auto header = [&](std::wstring name) { rows.push_back({ std::move(name), L"", true }); };
	auto add = [&](PCWSTR name, std::wstring value) { rows.push_back({ name, std::move(value) }); };
	auto yesNo = [](bool yes) { return std::wstring(yes ? L"Yes" : L"No"); };

	header(L"Distribution");
	add(L"Name", d.Name);
	add(L"Default", yesNo(d.Default));
	add(L"WSL version", std::to_wstring(d.Version));
	add(L"State", m_Props.Running ? std::format(L"Running ({} processes, {} threads)", m_Props.Processes, m_Props.Threads) : L"Stopped");
	if (!d.Flavor.empty() || !d.OsVersion.empty())
		add(L"Installed as", d.Flavor + (d.OsVersion.empty() ? L"" : L" " + d.OsVersion));
	add(L"Location", d.BasePath.starts_with(L"\\\\?\\") ? d.BasePath.substr(4) : d.BasePath);
	if (auto path = d.DiskImagePath(); !path.empty()) {
		add(L"Disk image", path);
		add(L"Disk image size", FormatHelper::FormatBytes(m_ImageSize));
	}
	add(L"Default user", m_Details && !m_Details->DefaultUser.empty() ? std::format(L"{} ({})", m_Details->DefaultUser, d.DefaultUid) : std::to_wstring(d.DefaultUid));
	add(L"Windows interop", yesNo(d.Flags & 1));
	add(L"Windows PATH appended", yesNo(d.Flags & 2));
	add(L"Windows drives mounted", yesNo(d.Flags & 4));
	add(L"Registry key", d.Id);

	if (m_Details) {
		auto& x = *m_Details;
		header(L"Linux");
		add(L"Release", x.PrettyName);
		add(L"Version", x.VersionId);
		add(L"Kernel", x.Kernel);
		add(L"Init", x.Init == L"systemd" ? L"systemd" : x.Init + L" (WSL's, no systemd)");
		add(L"Processors", std::to_wstring(x.Processors));
		add(L"Memory", FormatHelper::FormatBytes(x.MemoryTotal));
		if (x.DiskTotal)
			add(L"Root file system", std::format(L"{} used of {} ({:.1f}%), {} free", FormatHelper::FormatBytes(x.DiskUsed), FormatHelper::FormatBytes(x.DiskTotal),
				100.0 * x.DiskUsed / x.DiskTotal, FormatHelper::FormatBytes(x.DiskAvailable)));
		header(L"/etc/wsl.conf");
		if (!x.HasWslConf)
			add(L"(none)", L"");
		for (auto& [key, value] : x.WslConf)
			rows.push_back({ key, value });
	}

	// the user's, for every distribution
	header(L".wslconfig");
	if (!m_WslConfig)
		add(L"(none)", L"for every distribution");
	else
		for (auto& [key, value] : WslDistros::ParseConfig(*m_WslConfig))
			rows.push_back({ key, value });

	m_List.SetRows(std::move(rows));
}

LRESULT CWslDistroPage::OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Read();
	return 0;
}

LRESULT CWslDistroPage::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	ClipboardHelper::CopyText(m_hWnd, m_List.Text().c_str());
	return 0;
}

//
// CWslPerformancePage
//

CWslPerformancePage::CWslPerformancePage(WslDistroProperties const& props) : m_Props(props) {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"Performance";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_PERFORMANCE);
}

LRESULT CWslPerformancePage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	using namespace GraphCtrl;
	auto style = GCS_GRID | GCS_SCROLLGRID | GCS_FILL | GCS_AXISLABELS | GCS_LEGEND | GCS_TOOLTIP;
	m_Cpu.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Cpu.AddSeries(L"CPU", SeriesStyle{ PerfColors::User, PerfColors::User });
	m_Cpu.SetTitle(L"CPU (of the VM's processors)");
	m_Cpu.SetRange(0, 100);
	m_Cpu.SetValueFormatter(Format::Percent);

	m_Memory.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Memory.AddSeries(L"Resident", SeriesStyle{ PerfColors::Memory, PerfColors::Memory });
	m_Memory.SetTitle(L"Memory (its processes' resident)");
	m_Memory.SetRange(0, 1 << 20);
	m_Memory.SetAutoScale(true);
	m_Memory.SetValueFormatter(Format::Bytes);

	m_Processes.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Processes.AddSeries(L"Processes", SeriesStyle{ PerfColors::Send, PerfColors::Send });
	m_Processes.SetTitle(L"Processes");
	m_Processes.SetRange(0, 10);
	m_Processes.SetAutoScale(true);
	m_Processes.SetValueFormatter(Format::Number);

	m_Vm.Create(m_hWnd, 0, 0, 0, 0, WS_CHILD | WS_VISIBLE, style);
	m_Vm.AddSeries(L"In use", SeriesStyle{ PerfColors::GpuShared, PerfColors::GpuShared });
	m_Vm.SetTitle(L"WSL VM Memory (every distribution's)");
	m_Vm.SetRange(0, 1 << 30);
	m_Vm.SetAutoScale(true);
	m_Vm.SetValueFormatter(Format::Bytes);

	m_Text.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS, 0, IdText);
	m_Text.SetFont(GetFont());

	auto theme = WTLHelper::IsDarkMode() ? GraphTheme::Dark() : GraphTheme::Light();
	auto seconds = (int)WslDistroHistory::Capacity * m_Props.UpdateInterval / 1000;
	auto span = seconds % 60 == 0 ? std::format(L"{} minutes", seconds / 60) : std::format(L"{} seconds", seconds);
	for (auto graph : { &m_Cpu, &m_Memory, &m_Processes, &m_Vm }) {
		graph->SetHistoryLength(WslDistroHistory::Capacity);
		graph->SetTheme(theme);
		graph->SetTimeSpanText(span);
	}
	// the history first, then the expected interval: a burst of pushes isn't missed intervals
	Take();
	for (auto graph : { &m_Cpu, &m_Memory, &m_Processes, &m_Vm })
		graph->SetExpectedInterval(m_Props.UpdateInterval);
	if (!m_Props.History)
		m_Text.SetWindowText(m_Props.Running ? L"Waiting for the WSL tab's next sample..." : L"Not running since the WSL tab opened.");
	// the tab samples once a refresh; a quarter of it here is soon enough
	SetTimer(TimerId, (std::max)(250, m_Props.UpdateInterval / 4));

	CRect rc;
	GetClientRect(&rc);
	Layout(rc.Width(), rc.Height());
	return TRUE;
}

LRESULT CWslPerformancePage::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	KillTimer(TimerId);
	bHandled = FALSE;
	return 0;
}

LRESULT CWslPerformancePage::OnTimer(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled) {
	if (wParam != TimerId) {
		bHandled = FALSE;
		return 0;
	}
	Take();
	return 0;
}

void CWslPerformancePage::Take() {
	if (!m_Props.History)
		return;
	auto samples = m_Props.History->GetSince(m_Count);
	if (samples.empty())
		return;
	using GraphCtrl::MissingSample;
	for (auto& s : samples) {
		float cpu = s.Running ? s.Cpu : MissingSample;
		float memory = s.Running ? (float)s.Resident : MissingSample;
		float processes = s.Running ? (float)s.Processes : MissingSample;
		float vm = s.Running && s.VmTotal ? (float)s.VmUsed : MissingSample;
		m_Cpu.PushSamples(&cpu, 1);
		m_Memory.PushSamples(&memory, 1);
		m_Processes.PushSamples(&processes, 1);
		m_Vm.PushSamples(&vm, 1);
	}
	auto& last = samples.back();
	if (!last.Running)
		m_Text.SetWindowText(L"Not running.");
	else
		m_Text.SetWindowText(std::format(L"CPU: {:.2f}%    Resident: {}    Processes: {}    Threads: {}    WSL VM memory: {} of {}",
			last.Cpu, FormatHelper::FormatBytes(last.Resident), last.Processes, last.Threads,
			FormatHelper::FormatBytes(last.VmUsed), FormatHelper::FormatBytes(last.VmTotal)).c_str());
}

LRESULT CWslPerformancePage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	Layout(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
	return 0;
}

void CWslPerformancePage::Layout(int cx, int cy) {
	if (!m_Cpu.IsWindow())
		return;
	CRect units(0, 0, 7, 11);
	MapDialogRect(&units);
	int margin = units.right, lineHeight = units.bottom, gap = units.right / 2;
	m_Text.MoveWindow(margin, cy - margin - lineHeight, (std::max)(0, cx - 2 * margin), lineHeight);
	CRect area(margin, margin, cx - margin, cy - margin - lineHeight - gap);
	GraphCtrl::CGraphControl* graphs[] = { &m_Cpu, &m_Memory, &m_Processes, &m_Vm };
	// two columns when there's room, as the process sheet's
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

//
// CWslUnitsPage
//

CWslUnitsPage::CWslUnitsPage(WslDistroProperties const& props) : m_Props(props) {
	m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
	m_psp.pszTitle = L"Services";
	m_psp.pszIcon = MAKEINTRESOURCE(IDI_SERVICES);
}

LRESULT CWslUnitsPage::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	auto font = GetFont();
	auto dpi = ::GetDpiForWindow(m_hWnd);
	auto width = [&](int w) { return ::MulDiv(w, dpi, 96); };
	m_List.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
		0, IdList);
	m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_HEADERDRAGDROP);
	static const struct {
		PCWSTR Name;
		int Width, Format;
	} columns[] = {
		{ L"Unit", 200, LVCFMT_LEFT }, { L"State", 120, LVCFMT_LEFT }, { L"Startup", 70, LVCFMT_LEFT }, { L"Main PID", 65, LVCFMT_RIGHT },
		{ L"Memory", 75, LVCFMT_RIGHT }, { L"Tasks", 50, LVCFMT_RIGHT }, { L"Description", 260, LVCFMT_LEFT },
		{ L"Started", 180, LVCFMT_LEFT }, { L"Unit File", 280, LVCFMT_LEFT },
	};
	static_assert(_countof(columns) == (int)Column::Count);
	for (int i = 0; i < _countof(columns); i++)
		m_List.InsertColumn(i, columns[i].Name, columns[i].Format, width(columns[i].Width));
	ListViewHelper::EnableColumnDpiScaling(m_List);

	m_HideInactive.Create(m_hWnd, rcDefault, L"&Hide Inactive", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, IdHideInactive);
	m_Status.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, IdStatus);
	m_Start.Create(m_hWnd, rcDefault, L"&Start", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdStart);
	m_Stop.Create(m_hWnd, rcDefault, L"S&top...", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdStop);
	m_Restart.Create(m_hWnd, rcDefault, L"Res&tart...", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdRestart);
	m_Refresh.Create(m_hWnd, rcDefault, L"&Refresh", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdRefresh);
	for (HWND h : { m_HideInactive.m_hWnd, m_Status.m_hWnd, m_Start.m_hWnd, m_Stop.m_hWnd, m_Restart.m_hWnd, m_Refresh.m_hWnd })
		CWindow(h).SetFont(font);
	if (!m_Props.Running)
		m_Status.SetWindowText(L"Not running: start it to see its services.");
	UpdateButtons();
	CRect rc;
	GetClientRect(&rc);
	BOOL handled;
	OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
	return TRUE;
}

BOOL CWslUnitsPage::OnSetActive() {
	// read when first shown: the General page alone needn't ask
	if (!m_Read && m_Props.Running) {
		m_Read = true;
		Read();
	}
	return TRUE;
}

LRESULT CWslUnitsPage::OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	if (!m_List)
		return 0;
	int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
	CRect units(7, 48, 14, 4);
	MapDialogRect(&units);
	int margin = units.left, bw = units.top, bh = units.right, gap = units.bottom;
	CRect check(0, 0, 62, 0);
	MapDialogRect(&check);
	int y = cy - margin - bh;
	m_List.MoveWindow(margin, margin, (std::max)(0, cx - 2 * margin), (std::max)(0, y - 2 * gap - margin));
	int x = cx - margin - bw;
	for (auto* b : { &m_Refresh, &m_Restart, &m_Stop, &m_Start }) {
		b->MoveWindow(x, y, bw, bh);
		x -= bw + gap;
	}
	m_HideInactive.MoveWindow(margin, y, check.Width(), bh);
	int sx = margin + check.Width() + gap;
	m_Status.MoveWindow(sx, y, (std::max)(0, x + bw - gap - sx), bh);
	return 0;
}

LRESULT CWslUnitsPage::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	// whatever is running finishes (wsl.exe has a time limit); its answer finds no window and is dropped
	if (m_Reader.joinable())
		m_Reader.detach();
	if (m_Worker.joinable())
		m_Worker.detach();
	bHandled = FALSE;
	return 0;
}

void CWslUnitsPage::Read() {
	if (m_Reading || !m_Props.Running)
		return;
	m_Reading = true;
	m_Status.SetWindowText(L"Reading the services...");
	UpdateButtons();
	if (m_Reader.joinable())
		m_Reader.join();
	m_Reader = std::jthread([hWnd = m_hWnd, name = m_Props.Distro.Name] {
		auto result = std::make_unique<UnitsResult>();
		result->Ok = WslDistros::GetUnits(name, result->Units, result->Error);
		if (::PostMessage(hWnd, WM_UNITS, 0, reinterpret_cast<LPARAM>(result.get())))
			result.release();
		});
}

LRESULT CWslUnitsPage::OnUnits(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<UnitsResult> result(reinterpret_cast<UnitsResult*>(lParam));
	m_Reading = false;
	if (result->Ok) {
		m_Units = std::move(result->Units);
		Fill();
	}
	else {
		m_Units.clear();
		Fill();
		m_Status.SetWindowText((L"Can't read the services: " + result->Error.substr(0, result->Error.find(L'\r'))).c_str());
	}
	UpdateButtons();
	return 0;
}

bool CWslUnitsPage::IsInactive(WslUnit const& unit) {
	return unit.Active == L"inactive";
}

void CWslUnitsPage::Fill() {
	std::wstring selected;
	if (auto unit = GetSelected())
		selected = unit->Name;
	bool hide = m_HideInactive.GetCheck() == BST_CHECKED;
	m_Shown.clear();
	for (size_t i = 0; i < m_Units.size(); i++)
		if (!hide || !IsInactive(m_Units[i]))
			m_Shown.push_back(i);
	auto column = m_SortColumn;
	auto ascending = m_SortAscending;
	std::ranges::stable_sort(m_Shown, [&](size_t a, size_t b) {
		auto& x = m_Units[a];
		auto& y = m_Units[b];
		int cmp = 0;
		switch (column) {
			case Column::MainPid: cmp = x.MainPid < y.MainPid ? -1 : x.MainPid > y.MainPid ? 1 : 0; break;
			case Column::Memory: cmp = x.Memory < y.Memory ? -1 : x.Memory > y.Memory ? 1 : 0; break;
			case Column::Tasks: cmp = x.Tasks < y.Tasks ? -1 : x.Tasks > y.Tasks ? 1 : 0; break;
			default: cmp = ::_wcsicmp(GetText(x, column).c_str(), GetText(y, column).c_str()); break;
		}
		if (cmp == 0)
			cmp = ::_wcsicmp(x.Name.c_str(), y.Name.c_str());
		return ascending ? cmp < 0 : cmp > 0;
		});
	m_List.SetItemCountEx((int)m_Shown.size(), LVSICF_NOSCROLL);
	int sel = -1;
	for (size_t i = 0; i < m_Shown.size() && !selected.empty(); i++)
		if (m_Units[m_Shown[i]].Name == selected)
			sel = (int)i;
	m_List.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	if (sel >= 0) {
		m_List.SetItemState(sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_List.EnsureVisible(sel, FALSE);
	}
	m_List.RedrawItems(0, (std::max)(0, (int)m_Shown.size() - 1));
	auto active = std::ranges::count_if(m_Units, [](auto& u) { return u.Active == L"active"; });
	auto failed = std::ranges::count_if(m_Units, [](auto& u) { return u.Active == L"failed"; });
	if (!m_Units.empty())
		m_Status.SetWindowText(std::format(L"{} units, {} active{}", m_Units.size(), active, failed ? std::format(L", {} failed", failed) : L"").c_str());
}

std::wstring CWslUnitsPage::GetText(WslUnit const& u, Column column) const {
	switch (column) {
		case Column::Name: return u.Name;
		case Column::State: return u.Sub.empty() || u.Sub == u.Active ? u.Active : u.Active + L" (" + u.Sub + L")";
		case Column::Startup: return u.Load == L"not-found" ? L"not found" : u.UnitFile;
		case Column::MainPid: return u.MainPid ? std::to_wstring(u.MainPid) : L"";
		case Column::Memory: return FormatHelper::FormatBytes(u.Memory);
		case Column::Tasks: return u.Tasks ? std::to_wstring(u.Tasks) : L"";
		case Column::Description: return u.Description == u.Name ? L"" : u.Description;
		case Column::Started: return u.Started;
		case Column::Path: return u.Path;
	}
	return L"";
}

WslUnit const* CWslUnitsPage::GetSelected() const {
	int sel = m_List.GetSelectedIndex();
	return sel >= 0 && sel < (int)m_Shown.size() ? &m_Units[m_Shown[sel]] : nullptr;
}

void CWslUnitsPage::UpdateButtons() {
	auto unit = GetSelected();
	bool idle = m_Props.Running && !m_Busy && !m_Reading;
	bool active = unit && !IsInactive(*unit);
	m_Start.EnableWindow(idle && unit && !active && unit->Load != L"not-found" && unit->UnitFile != L"masked");
	m_Stop.EnableWindow(idle && active);
	m_Restart.EnableWindow(idle && unit && unit->Load != L"not-found" && unit->UnitFile != L"masked");
	m_Refresh.EnableWindow(idle);
	m_HideInactive.EnableWindow(m_Props.Running);
}

LRESULT CWslUnitsPage::OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto di = reinterpret_cast<NMLVDISPINFO*>(hdr);
	auto& item = di->item;
	if ((item.mask & LVIF_TEXT) && item.iItem < (int)m_Shown.size())
		wcsncpy_s(item.pszText, item.cchTextMax, GetText(m_Units[m_Shown[item.iItem]], (Column)item.iSubItem).c_str(), _TRUNCATE);
	return 0;
}

LRESULT CWslUnitsPage::OnColumnClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto column = (Column)reinterpret_cast<NMLISTVIEW*>(hdr)->iSubItem;
	if (column == m_SortColumn)
		m_SortAscending = !m_SortAscending;
	else {
		m_SortColumn = column;
		// numbers: the largest first
		m_SortAscending = !(column == Column::Memory || column == Column::Tasks);
	}
	Fill();
	return 0;
}

LRESULT CWslUnitsPage::OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	UpdateButtons();
	return 0;
}

LRESULT CWslUnitsPage::OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	GoToProcess();
	return 0;
}

LRESULT CWslUnitsPage::OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto cd = reinterpret_cast<NMLVCUSTOMDRAW*>(hdr);
	switch (cd->nmcd.dwDrawStage) {
		case CDDS_PREPAINT:
			return CDRF_NOTIFYITEMDRAW;
		case CDDS_ITEMPREPAINT:
		{
			auto index = (size_t)cd->nmcd.dwItemSpec;
			if (index >= m_Shown.size())
				break;
			auto& u = m_Units[m_Shown[index]];
			if (u.Active == L"failed")
				cd->clrText = RGB(230, 70, 70);
			else if (IsInactive(u))
				cd->clrText = RGB(128, 128, 128);
			break;
		}
	}
	return CDRF_DODEFAULT;
}

LRESULT CWslUnitsPage::OnListKeyDown(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto kd = reinterpret_cast<NMLVKEYDOWN*>(hdr);
	if (kd->wVKey == 'C' && ::GetKeyState(VK_CONTROL) < 0)
		Copy();
	else if (kd->wVKey == VK_F5)
		Read();
	return 0;
}

void CWslUnitsPage::Copy() {
	auto unit = GetSelected();
	if (!unit)
		return;
	std::wstring text;
	for (int c = 0; c < (int)Column::Count; c++)
		text += (c ? L"\t" : L"") + GetText(*unit, (Column)c);
	ClipboardHelper::CopyText(m_hWnd, text.c_str());
}

void CWslUnitsPage::GoToProcess() {
	auto unit = GetSelected();
	if (!unit || !unit->MainPid || !::IsWindow(m_Props.View))
		return;
	auto distro = std::make_unique<std::wstring>(m_Props.Distro.Name);
	if (::PostMessage(m_Props.View, WM_WSL_GOTO_PROCESS, unit->MainPid, reinterpret_cast<LPARAM>(distro.get())))
		distro.release();
}

LRESULT CWslUnitsPage::OnContextMenu(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam, BOOL& bHandled) {
	if ((HWND)wParam != m_List) {
		bHandled = FALSE;
		return 0;
	}
	POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	int sel = m_List.GetSelectedIndex();
	if (pt.x == -1 && pt.y == -1) {
		// the keyboard's: at the selected item
		CRect rc;
		if (sel < 0 || !m_List.GetItemRect(sel, &rc, LVIR_LABEL))
			return 0;
		pt = { rc.left, rc.bottom };
		m_List.ClientToScreen(&pt);
	}
	else {
		POINT client = pt;
		m_List.ScreenToClient(&client);
		LVHITTESTINFO hti{ client };
		if (m_List.HitTest(&hti) < 0)
			return 0;
	}
	auto unit = GetSelected();
	if (!unit)
		return 0;
	enum { GoTo = 1, Copy_ };
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | (unit->MainPid && ::IsWindow(m_Props.View) ? 0 : MF_GRAYED), GoTo, L"&Go to Main Process");
	menu.SetMenuDefaultItem(GoTo);
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (m_Start.IsWindowEnabled() ? 0 : MF_GRAYED), IdStart, L"&Start");
	menu.AppendMenu(MF_STRING | (m_Stop.IsWindowEnabled() ? 0 : MF_GRAYED), IdStop, L"S&top...");
	menu.AppendMenu(MF_STRING | (m_Restart.IsWindowEnabled() ? 0 : MF_GRAYED), IdRestart, L"Res&tart...");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, Copy_, L"&Copy\tCtrl+C");
	switch (int cmd = (int)::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, m_hWnd, nullptr)) {
		case GoTo: GoToProcess(); break;
		case Copy_: Copy(); break;
		case IdStart: case IdStop: case IdRestart:
		{
			BOOL handled;
			OnAction(0, (WORD)cmd, nullptr, handled);
			break;
		}
	}
	return 0;
}

LRESULT CWslUnitsPage::OnAction(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	RunAction(wID == IdStart ? WslUnitAction::Start : wID == IdStop ? WslUnitAction::Stop : WslUnitAction::Restart);
	return 0;
}

void CWslUnitsPage::RunAction(WslUnitAction action) {
	auto unit = GetSelected();
	if (!unit || m_Busy)
		return;
	auto name = unit->Name;
	auto& distro = m_Props.Distro.Name;
	if (action != WslUnitAction::Start) {
		auto text = std::format(L"{} {} in {}?\n\n{}", action == WslUnitAction::Stop ? L"Stop" : L"Restart", name, distro,
			unit->Description.empty() || unit->Description == name ? std::wstring() : unit->Description);
		if (AtlMessageBox(m_hWnd, text.c_str(), IDR_MAINFRAME, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
			return;
	}
	PCWSTR verb = action == WslUnitAction::Start ? L"Starting" : action == WslUnitAction::Stop ? L"Stopping" : L"Restarting";
	m_Busy = true;
	m_Status.SetWindowText(std::format(L"{} {}...", verb, name).c_str());
	UpdateButtons();
	if (m_Worker.joinable())
		m_Worker.join();
	m_Worker = std::jthread([hWnd = m_hWnd, distro, name, action] {
		auto result = std::make_unique<ActionResult>();
		result->What = name;
		result->Ok = WslDistros::ControlUnit(distro, name, action, result->Error);
		if (::PostMessage(hWnd, WM_ACTION_DONE, 0, reinterpret_cast<LPARAM>(result.get())))
			result.release();
		});
}

LRESULT CWslUnitsPage::OnActionDone(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
	std::unique_ptr<ActionResult> result(reinterpret_cast<ActionResult*>(lParam));
	m_Busy = false;
	if (!result->Ok)
		AtlMessageBox(m_hWnd, (result->What + L":\n\n" + result->Error).c_str(), IDR_MAINFRAME, MB_ICONERROR);
	// its new state, either way
	Read();
	return 0;
}

LRESULT CWslUnitsPage::OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Read();
	return 0;
}

LRESULT CWslUnitsPage::OnHideInactive(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Fill();
	UpdateButtons();
	return 0;
}

//
// CWslDistroSheet
//

CWslDistroSheet::CWslDistroSheet(WslDistroProperties props) : m_Props(std::move(props)) {
	m_Title = m_Props.Distro.Name + L" Properties";
	SetTitle(m_Title.c_str());
	m_psh.dwFlags |= PSH_NOCONTEXTHELP | PSH_NOAPPLYNOW;
	auto module = _Module.GetResourceInstance();
	::LoadIconWithScaleDown(module, MAKEINTRESOURCE(IDI_WSL), ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON), &m_Icon.m_hIcon);
	::LoadIconWithScaleDown(module, MAKEINTRESOURCE(IDI_WSL), ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), &m_SmallIcon.m_hIcon);
	m_General = std::make_unique<CWslDistroPage>(m_Props);
	AddPage(*m_General);
	m_Performance = std::make_unique<CWslPerformancePage>(m_Props);
	AddPage(*m_Performance);
	m_Units = std::make_unique<CWslUnitsPage>(m_Props);
	AddPage(*m_Units);
	m_Cgroups = std::make_unique<CWslCgroupsPage>(m_Props);
	AddPage(*m_Cgroups);
	m_PidNamespaces = std::make_unique<CWslPidNamespacesPage>(m_Props);
	AddPage(*m_PidNamespaces);
}

void CWslDistroSheet::OnSheetInitialized() {
	BaseSheet::OnSheetInitialized();
	// a window of its own: the main window belongs to another thread
	ModifyStyleEx(0, WS_EX_APPWINDOW);
	SetIcon(m_Icon, TRUE);
	SetIcon(m_SmallIcon, FALSE);
	// only a Close button: nothing to apply or cancel (Cancel hidden, so Escape and the close box still close it)
	CWindow(GetDlgItem(IDCANCEL)).ShowWindow(SW_HIDE);
	GetDlgItem(IDOK).SetWindowText(L"Close");
	PostMessage(WM_NEXTDLGCTL, (WPARAM)GetDlgItem(IDOK).m_hWnd, TRUE);
	DarkMode::setDarkTitleBarEx(m_hWnd, true);
}

void ShowWslDistroProperties(WslDistroProperties props) {
	SheetThread::Start([props = std::move(props)](std::atomic<HWND>& window) mutable {
		CWslDistroSheet sheet(std::move(props));
		SheetThread::Run(sheet, window);
		});
}
