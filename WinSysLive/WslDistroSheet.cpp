#include "pch.h"
#include "WslDistroSheet.h"
#include "SheetThread.h"
#include "FormatHelper.h"
#include <WTLHelper.h>
#include <ClipboardHelper.h>
#include <DpiHelper.h>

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
