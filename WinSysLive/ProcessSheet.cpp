#include "pch.h"
#include "ProcessSheet.h"
#include "AppSettings.h"
#include <WTLHelper.h>
#include <WinSys/ServiceManager.h>
#include <WinSys/DotNet.h>
#include "SheetThread.h"

using namespace WinSys;

namespace {
	const UINT_PTR SampleTimerId = 1;

	bool IsInJob(ProcessProperties const& props) {
		// the sheet's process, not another that got its ID
		auto hProcess = OpenSheetProcess(props, PROCESS_QUERY_LIMITED_INFORMATION);
		BOOL inJob = FALSE;
		return hProcess && ::IsProcessInJob(hProcess.get(), nullptr, &inJob) && inJob;
	}

	// whether the CLR runs in the process (as the process list's .NET color tells)
	bool IsDotNet(ProcessProperties const& props) {
		return DotNetInfo::HasFrameworkRuntime(props.Id, props.SessionId) || DotNetInfo::GetCoreRuntimeProcesses().contains(props.Id)
			|| DotNetInfo::HasRuntimeModule(props.Id);
	}

	// the running services the process hosts
	size_t CountHostedServices(uint32_t pid) {
		return std::ranges::count_if(ServiceManager::EnumServices(ServiceEnumType::AllServices, ServiceEnumState::Active),
			[&](auto& svc) { return svc.GetStatusProcess().ProcessId == pid; });
	}
}

CProcessSheet::CProcessSheet(ProcessProperties props) : m_Props(std::move(props)) {
	m_Title = std::format(L"{} ({}) Properties", m_Props.ImageName, m_Props.Id);
	SetTitle(m_Title.c_str());
	// no Apply: nothing on the pages waits to be applied (the process's permissions are edited in the ACL editor's own
	// dialog, the General page's Security...)
	m_psh.dwFlags |= PSH_NOCONTEXTHELP | PSH_NOAPPLYNOW;

	if (!m_Props.ImagePath.empty())
		::ExtractIconEx(m_Props.ImagePath.c_str(), 0, &m_Icon.m_hIcon, &m_SmallIcon.m_hIcon, 1);
	// no icon of its own: the system's application icon, as the process list shows
	// (CIcon::LoadIcon would look for IDI_APPLICATION in the app's resources)
	if (!m_Icon)
		::LoadIconWithScaleDown(nullptr, IDI_APPLICATION, ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON), &m_Icon.m_hIcon);
	if (!m_SmallIcon)
		::LoadIconWithScaleDown(nullptr, IDI_APPLICATION, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), &m_SmallIcon.m_hIcon);

	// the pages' order is the tabs'
	m_General = std::make_unique<CProcGeneralPage>(m_Props, m_Icon);
	AddPage(*m_General);
	m_Performance = std::make_unique<CProcPerformancePage>(m_Props);
	AddPage(*m_Performance);
	if (!WinSys::GpuInfo::GetAdapters().empty()) {
		m_Gpu = std::make_unique<CProcGpuPage>(m_Props);
		AddPage(*m_Gpu);
	}
	m_Statistics = std::make_unique<CProcStatsPage>(m_Props, m_Snapshot);
	AddPage(*m_Statistics);
	m_Environment = std::make_unique<CProcEnvironmentPage>(m_Props);
	AddPage(*m_Environment);
	m_Memory = std::make_unique<CProcMemoryPage>(m_Props);
	AddPage(*m_Memory);
	m_Heaps = std::make_unique<CProcHeapsPage>(m_Props, m_Snapshot);
	AddPage(*m_Heaps);
	m_Token = std::make_unique<CProcTokenPage>(m_Props);
	AddPage(*m_Token);
	m_Windows = std::make_unique<CProcWindowsPage>(m_Props);
	AddPage(*m_Windows);
	m_Threads = std::make_unique<CProcThreadsPage>(m_Props, m_Snapshot);
	AddPage(*m_Threads);
	m_Modules = std::make_unique<CProcModulesPage>(m_Props, L"Modules", IDI_MODULES);
	AddPage(*m_Modules);
	m_Unloaded = std::make_unique<CProcUnloadedPage>(m_Props, m_Snapshot);
	AddPage(*m_Unloaded);
	m_Image = std::make_unique<CProcImagePage>(m_Props);
	m_ImageTab = GetPageCount();
	AddPage(*m_Image);
	if (IsDotNet(m_Props)) {
		m_DotNet = std::make_unique<CProcDotNetPage>(m_Props);
		AddPage(*m_DotNet);
	}
	m_Handles = std::make_unique<CProcHandlesPage>(m_Props, L"Handles", IDI_HANDLES);
	AddPage(*m_Handles);
	m_TcpIp = std::make_unique<CProcTcpIpPage>(m_Props, m_Snapshot);
	AddPage(*m_TcpIp);
	if (IsInJob(m_Props)) {
		m_Job = std::make_unique<CProcJobPage>(m_Props, m_Snapshot);
		AddPage(*m_Job);
	}
	if (auto count = CountHostedServices(m_Props.Id); count > 0) {
		m_Services = std::make_unique<CProcServicesPage>(m_Props, count == 1 ? L"Service" : L"Services");
		AddPage(*m_Services);
	}
}

void CProcessSheet::OnSheetInitialized() {
	BaseSheet::OnSheetInitialized();
	if (m_ImageTab >= 0) {
		// the executable's icon at the tab's size (the sheet's small one, the application icon, for a file without any);
		// added to the tab's image list, which the sheet makes again in a new size on a DPI change
		auto size = DpiHelper::SmallIconSize(m_hWnd);
		CIcon icon;
		if (m_Props.ImagePath.empty() || FAILED(::SHDefExtractIconW(m_Props.ImagePath.c_str(), 0, 0, &icon.m_hIcon, nullptr, MAKELONG(size, size))))
			icon = (HICON)::CopyImage(m_SmallIcon, IMAGE_ICON, size, size, 0);
		CTabCtrl tabs(GetTabControl());
		CImageList images(tabs.GetImageList());
		TCITEM item{ TCIF_IMAGE };
		item.iImage = images && icon ? images.AddIcon(icon) : -1;
		tabs.SetItem(m_ImageTab, &item);
	}
	m_AclTheming.Install(m_hWnd);

	// a window of its own: the main window belongs to another thread
	ModifyStyleEx(0, WS_EX_APPWINDOW);
	SetIcon(m_Icon, TRUE);
	SetIcon(m_SmallIcon, FALSE);

	// only a Close button: nothing to apply or cancel
	CWindow cancel(GetDlgItem(IDCANCEL));
	// hidden, not disabled: Escape and the close box still close the sheet
	cancel.ShowWindow(SW_HIDE);
	GetDlgItem(IDOK).SetWindowText(L"Close");
	// rather than the first field, with its text selected
	PostMessage(WM_NEXTDLGCTL, (WPARAM)GetDlgItem(IDOK).m_hWnd, TRUE);

	// the controls are themed by WTLHelper's hook (InitThread), the title bar is not
	DarkMode::setDarkTitleBarEx(m_hWnd, true);

	Sample();
	SetTimer(SampleTimerId, m_Props.UpdateInterval, nullptr);
}

LRESULT CProcessSheet::OnTimer(UINT /*uMsg*/, WPARAM id, LPARAM /*lParam*/, BOOL& bHandled) {
	if (id != SampleTimerId) {
		bHandled = FALSE;
		return 0;
	}
	Sample();
	return 0;
}

void CProcessSheet::Sample() {
	m_Snapshot.Take();
	m_Performance->OnSample(m_Snapshot);
	// every sample, as the Performance page: its graphs have history when it's shown
	if (m_Gpu)
		m_Gpu->OnSample(m_Snapshot);
	if (m_Statistics->IsWindow() && GetActivePage() == m_Statistics->m_hWnd)
		m_Statistics->OnSample(m_Snapshot);
	if (m_Threads->IsWindow() && GetActivePage() == m_Threads->m_hWnd)
		m_Threads->OnSample(m_Snapshot);
	if (m_Modules->IsWindow() && GetActivePage() == m_Modules->m_hWnd)
		m_Modules->OnSample(m_Snapshot);
	if (m_Handles->IsWindow() && GetActivePage() == m_Handles->m_hWnd)
		m_Handles->OnSample(m_Snapshot);
	if (m_Unloaded->IsWindow() && GetActivePage() == m_Unloaded->m_hWnd)
		m_Unloaded->OnSample(m_Snapshot);
	if (m_Heaps->IsWindow() && GetActivePage() == m_Heaps->m_hWnd)
		m_Heaps->OnSample(m_Snapshot);
	if (m_TcpIp->IsWindow() && GetActivePage() == m_TcpIp->m_hWnd)
		m_TcpIp->OnSample(m_Snapshot);
	if (m_Job && m_Job->IsWindow() && GetActivePage() == m_Job->m_hWnd)
		m_Job->OnSample(m_Snapshot);
	if (m_Snapshot.Exited())
		KillTimer(SampleTimerId);
}

void ShowProcessProperties(ProcessProperties props) {
	SheetThread::Start([props = std::move(props)](std::atomic<HWND>& window) mutable {
		CProcessSheet sheet(std::move(props));
		SheetThread::Run(sheet, window);
		});
}

void SetProcessPropertiesTopmost(bool topmost) {
	SheetThread::SetTopmost(topmost);
}

void CloseProcessProperties() {
	SheetThread::CloseAll();
}
