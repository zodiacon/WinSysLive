#include "pch.h"
#include "ComRegistrationDlg.h"
#include "RegistryEditor.h"
#include "ListExport.h"
#include "FormatHelper.h"
#include <WinSys/Helpers.h>
#include <WTLHelper.h>
#include <ListViewhelper.h>
#include <ClipboardHelper.h>
#include "ComPermissionInfo.h"
#include "ComAppIdConcern.h"
#include <thread>

using namespace WinSys;

namespace {
	std::wstring Lower(std::wstring text) {
		::CharLowerBuff(text.data(), (DWORD)text.size());
		return text;
	}

	// oleaut32's PSOAInterface: marshals any interface its type library describes
	constexpr PCWSTR UniversalMarshaler = L"{00020424-0000-0000-C000-000000000046}";

	PCWSTR RegisteredText(bool package, bool perUser, bool overrides, bool overridden) {
		if (package)
			return L"Package";
		if (perUser)
			return overrides ? L"User (over machine)" : L"User";
		return overridden ? L"Machine (under user's)" : L"Machine";
	}

	std::wstring TimeText(int64_t time) {
		return time ? std::wstring(FormatHelper::FormatDateTime(time)) : L"";
	}

	std::wstring LocaleText(uint32_t lcid) {
		if (lcid == 0)
			return L"Neutral";
		WCHAR name[128];
		auto id = std::format(L"{:x}", lcid);
		return ::GetLocaleInfo(lcid, LOCALE_SENGLISHDISPLAYNAME, name, _countof(name)) ? std::format(L"{} ({})", name, id) : id;
	}

	// HKLM or HKCU's Software\Classes, or the package's key, as the Registry Editor's address bar takes them
	std::wstring ClassesPath(std::wstring const& package, bool perUser, bool wow64) {
		if (!package.empty())
			return L"Computer\\HKEY_CLASSES_ROOT\\PackagedCom\\Package\\" + package + L"\\";
		return std::wstring(L"Computer\\") + (perUser ? L"HKEY_CURRENT_USER" : L"HKEY_LOCAL_MACHINE") + L"\\SOFTWARE\\Classes\\"
			+ (wow64 ? L"WOW6432Node\\" : L"");
	}
}

std::span<CComRegistrationDlg::ColumnInfo const> CComRegistrationDlg::ColumnsOf(Tab tab) {
	static const ColumnInfo classes[] = {
		{ L"Name", 220 }, { L"CLSID", 270 }, { L"ProgID", 180 }, { L"Type", 120 }, { L"Concern", 260 }, { L"Server", 330 }, { L"Threading", 80 },
		{ L"App ID", 270 }, { L"App Name", 160 }, { L"Service", 110 }, { L"Run As", 110 }, { L"Registered", 130 },
		{ L"View", 55 }, { L"Signature", 200 }, { L"Package", 250 }, { L"Last Changed", 140 }, { L"Treat As", 300 },
		{ L"Elevation", 120 },
	};
	static const ColumnInfo interfaces[] = {
		{ L"Name", 240 }, { L"IID", 270 }, { L"Proxy/Stub", 270 }, { L"Proxy/Stub Name", 170 }, { L"Proxy/Stub DLL", 280 },
		{ L"Methods", 65, true }, { L"Type Library", 290 }, { L"Type Library Name", 200 }, { L"Concern", 260 }, { L"Registered", 130 },
		{ L"View", 55 }, { L"Package", 250 }, { L"Last Changed", 140 },
	};
	static const ColumnInfo typeLibs[] = {
		{ L"Name", 280 }, { L"LIBID", 270 }, { L"Version", 60, true }, { L"Locale", 90 }, { L"64-bit File", 330 }, { L"32-bit File", 330 },
		{ L"Concern", 260 }, { L"Flags", 110 }, { L"Help Folder", 200 }, { L"Interop Assembly", 250 }, { L"Registered", 130 },
		{ L"Package", 250 }, { L"Last Changed", 140 },
	};
	static const ColumnInfo appIds[] = {
		{ L"Name", 220 }, { L"App ID", 270 }, { L"Run As", 140 }, { L"Service", 130 }, { L"Surrogate", 100 }, { L"Authentication", 120 },
		{ L"Launch", 75 }, { L"Access", 75 }, { L"Classes", 60, true }, { L"Executables", 160 }, { L"Remote Server", 100 },
		{ L"Concern", 300 }, { L"Registered", 130 }, { L"Last Changed", 140 },
	};
	static_assert(_countof(classes) == (int)Column::_Count);
	static_assert(_countof(interfaces) == (int)InterfaceColumn::_Count);
	static_assert(_countof(typeLibs) == (int)TypeLibColumn::_Count);
	static_assert(_countof(appIds) == (int)AppIdColumn::_Count);
	switch (tab) {
		case Tab::Interfaces: return interfaces;
		case Tab::TypeLibs: return typeLibs;
		case Tab::AppIds: return appIds;
	}
	return classes;
}

LRESULT CComRegistrationDlg::OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	SetIcon(AtlLoadIconImage(IDI_COM, LR_SHARED, ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON)), TRUE);
	SetIcon(AtlLoadIconImage(IDI_COM, LR_SHARED, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON)), FALSE);

	m_Tabs.Attach(GetDlgItem(IDC_CR_TABS));
	int tab = 0;
	// the icons as CreateImages orders them: a class's object, and the other tabs' rows' own
	for (auto [name, image] : { std::pair{ L"Classes", 3 }, std::pair{ L"Interfaces", 4 }, std::pair{ L"Type Libraries", 5 },
		std::pair{ L"App IDs", 6 } })
		m_Tabs.InsertItem(tab++, TCIF_TEXT | TCIF_IMAGE, name, image, 0);
	// above the tab control, which would otherwise paint over them (see the Network Information dialog)
	for (auto id : { IDC_CR_FILTER, IDC_CR_MACHINE, IDC_CR_USER, IDC_CR_32BIT, IDC_CR_SUSPICIOUS, IDC_CR_LIST })
		GetDlgItem(id).SetWindowPos(HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	m_List.Attach(GetDlgItem(IDC_CR_LIST));
	m_List.ModifyStyle(0, LVS_SHAREIMAGELISTS);
	m_List.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_HEADERDRAGDROP);
	InitColumns();
	ListViewHelper::EnableColumnDpiScaling(m_List);
	CreateImages();
	UpdateControls();
	CheckDlgButton(IDC_CR_MACHINE, BST_CHECKED);
	CheckDlgButton(IDC_CR_USER, BST_CHECKED);
	CheckDlgButton(IDC_CR_32BIT, BST_CHECKED);
	m_Signatures.Init(m_hWnd, WM_COMREG_SIGNED);
	m_AclTheming.Install(m_hWnd);
	s_Current = this;
	m_FilterHook = ::SetWindowsHookEx(WH_MSGFILTER, MessageFilter, nullptr, ::GetCurrentThreadId());

	DlgResize_Init(true, true);
	InitDpi();
	CenterWindow(GetParent());
	Load();
	// the filter, not the tabs, which come first
	GetDlgItem(IDC_CR_FILTER).SetFocus();
	return FALSE;
}

void CComRegistrationDlg::InitColumns() {
	auto columns = ColumnsOf(m_Tab);
	auto& state = m_States[(int)m_Tab];
	auto dpi = ::GetDpiForWindow(m_hWnd);
	m_List.SetRedraw(FALSE);
	while (m_List.DeleteColumn(0))
		;
	for (int i = 0; i < (int)columns.size(); i++)
		m_List.InsertColumn(i, columns[i].Name, columns[i].Number ? LVCFMT_RIGHT : LVCFMT_LEFT,
			::MulDiv(state.Widths.empty() ? columns[i].Width : state.Widths[i], dpi, 96));
	if (!state.Order.empty())
		m_List.SetColumnOrderArray((int)state.Order.size(), state.Order.data());
	m_List.SetRedraw(TRUE);
}

void CComRegistrationDlg::SaveColumns() {
	auto count = (int)ColumnsOf(m_Tab).size();
	auto& state = m_States[(int)m_Tab];
	auto dpi = ::GetDpiForWindow(m_hWnd);
	state.Widths.resize(count);
	state.Order.resize(count);
	for (int i = 0; i < count; i++)
		state.Widths[i] = ::MulDiv(m_List.GetColumnWidth(i), 96, dpi);
	m_List.GetColumnOrderArray(count, state.Order.data());
}

void CComRegistrationDlg::UpdateControls() {
	static const PCWSTR cues[] = {
		L"Filter by name, CLSID, ProgID, server, app ID or package",
		L"Filter by name, IID, proxy/stub, type library or package",
		L"Filter by name, LIBID, file or package",
		L"Filter by name, app ID, account, service or executable",
	};
	static_assert(_countof(cues) == (int)Tab::_Count);
	::SendDlgItemMessage(m_hWnd, IDC_CR_FILTER, EM_SETCUEBANNER, TRUE, (LPARAM)cues[(int)m_Tab]);
	// the two views share the type libraries and the app IDs
	GetDlgItem(IDC_CR_32BIT).EnableWindow(m_Tab == Tab::Classes || m_Tab == Tab::Interfaces);
}

LRESULT CComRegistrationDlg::OnTabChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	auto sel = m_Tabs.GetCurSel();
	if (sel < 0 || sel >= (int)Tab::_Count || (Tab)sel == m_Tab)
		return 0;
	KeepSelection();
	SaveColumns();
	// no rows while the columns change
	m_Rows.clear();
	m_List.SetItemCountEx(0, 0);
	m_Tab = (Tab)sel;
	InitColumns();
	UpdateControls();
	ShowRows();
	return 0;
}

LRESULT CComRegistrationDlg::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	if (m_FilterHook)
		::UnhookWindowsHookEx(m_FilterHook);
	m_FilterHook = nullptr;
	if (s_Current == this)
		s_Current = nullptr;
	bHandled = FALSE;
	return 0;
}

LRESULT CALLBACK CComRegistrationDlg::MessageFilter(int code, WPARAM wParam, LPARAM lParam) {
	auto self = s_Current;
	if (code == MSGF_DIALOGBOX && self) {
		auto msg = reinterpret_cast<MSG*>(lParam);
		// Ctrl+F (not with Alt or Shift) in any of the dialog's controls; the ACL editor's dialogs have their own loops
		if (msg->message == WM_KEYDOWN && msg->wParam == 'F' && (::GetKeyState(VK_CONTROL) & 0x8000)
			&& !(::GetKeyState(VK_MENU) & 0x8000) && !(::GetKeyState(VK_SHIFT) & 0x8000)
			&& (msg->hwnd == self->m_hWnd || self->IsChild(msg->hwnd))) {
			CEdit filter(self->GetDlgItem(IDC_CR_FILTER));
			filter.SetFocus();
			filter.SetSelAll();
			return TRUE;	// handled: the dialog doesn't see it
		}
	}
	return ::CallNextHookEx(nullptr, code, wParam, lParam);
}

void CComRegistrationDlg::CreateImages() {
	auto size = ::GetSystemMetricsForDpi(SM_CXSMICON, ::GetDpiForWindow(m_hWnd));
	CImageList images;
	images.Create(size, size, ILC_COLOR32 | ILC_MASK, 7, 0);
	// ImageOf's order, and the tabs'
	for (auto id : { IDI_MODULES, IDI_COM_SERVER, IDI_COM_SERVICE, IDI_OBJECT, IDI_COM_INTERFACE, IDI_MODULE_DATA, IDI_COM }) {
		HICON icon = (HICON)::LoadImage(_Module.GetResourceInstance(), MAKEINTRESOURCE(id), IMAGE_ICON, size, size, LR_DEFAULTCOLOR);
		images.AddIcon(icon);
		::DestroyIcon(icon);
	}
	// the list (LVS_SHAREIMAGELISTS) and the tabs share it: m_Images owns it, the old one destroyed once it's replaced
	m_List.SetImageList(images, LVSIL_SMALL);
	m_Tabs.SetImageList(images);
	m_Images.Attach(images.Detach());
}

int CComRegistrationDlg::ImageOf(ComServerType type) {
	switch (type) {
		case ComServerType::InProc: case ComServerType::Surrogate: case ComServerType::Handler: return 0;
		case ComServerType::LocalServer: return 1;
		case ComServerType::Service: return 2;
	}
	return 3;
}

int CComRegistrationDlg::ImageOf(int index) const {
	switch (m_Tab) {
		case Tab::Interfaces: return 4;
		case Tab::TypeLibs: return 5;
		case Tab::AppIds: return m_AppIds[index].ServiceName.empty() ? 6 : 2;
	}
	return ImageOf(m_Classes[index].Type);
}

LRESULT CComRegistrationDlg::OnDpiChanged(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	CreateImages();
	// the layout's handlers too
	bHandled = FALSE;
	return 0;
}

void CComRegistrationDlg::Load() {
	if (m_Load)
		return;
	GetDlgItem(IDC_CR_REFRESH).EnableWindow(FALSE);
	// the thread holds the state, not the dialog, so closing needn't wait for it
	m_Load = std::make_shared<LoadState>();
	UpdateStatus();
	std::thread([state = m_Load, hWnd = m_hWnd] {
		// each thread with COM: packaged classes' display names may need the resource loader (SHLoadIndirectString)
		auto run = [](auto&& read) {
			auto com = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			read();
			if (SUCCEEDED(com))
				::CoUninitialize();
		};
		// a loop: a range insert's exception handling warns (C4530) where the app is built without exceptions
		auto append = [](auto& to, auto& from) {
			to.reserve(to.size() + from.size());
			for (auto& item : from)
				to.push_back(std::move(item));
		};
		std::vector<ComInterfaceRegistration> interfaces, interfaces32;
		std::vector<ComTypeLibRegistration> typeLibs;
		std::vector<ComAppIdRegistration> appIds;
		std::thread first([&] { run([&] { interfaces = ComRegistry::EnumInterfaces(false); }); });
		std::thread second([&] {
			run([&] {
				interfaces32 = ComRegistry::EnumInterfaces(true);
				typeLibs = ComRegistry::EnumTypeLibs();
				appIds = ComRegistry::EnumAppIds();
				});
			});
		run([&] {
			auto classes = ComRegistry::EnumClasses(false);
			auto wow64 = ComRegistry::EnumClasses(true);
			append(classes, wow64);
			std::lock_guard lock(state->Lock);
			state->Classes = std::move(classes);
			state->ClassesRead = true;
			});
		if (::IsWindow(hWnd))
			::PostMessage(hWnd, WM_COMREG_READ, 0, 0);
		first.join();
		second.join();
		append(interfaces, interfaces32);
		{
			std::lock_guard lock(state->Lock);
			state->Interfaces = std::move(interfaces);
			state->TypeLibs = std::move(typeLibs);
			state->AppIds = std::move(appIds);
			state->Done = true;
		}
		if (::IsWindow(hWnd))
			::PostMessage(hWnd, WM_COMREG_READ, 0, 0);
		}).detach();
}

LRESULT CComRegistrationDlg::OnRead(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	if (!m_Load)
		return 0;
	// before the registrations the rows index are replaced
	KeepSelection();
	bool classes, rest;
	{
		std::lock_guard lock(m_Load->Lock);
		classes = m_Load->ClassesRead;
		rest = m_Load->Done;
		if (classes) {
			m_Classes = std::move(m_Load->Classes);
			m_Load->ClassesRead = false;
		}
		if (rest) {
			m_Interfaces = std::move(m_Load->Interfaces);
			m_TypeLibs = std::move(m_Load->TypeLibs);
			m_AppIds = std::move(m_Load->AppIds);
		}
	}
	if (classes) {
		m_ClassesRead = true;
		m_ByClsid.clear();
		m_ClassesByAppId.clear();
		for (int i = 0; i < (int)m_Classes.size(); i++) {
			auto& c = m_Classes[i];
			if (c.OverriddenByUser)
				continue;
			m_ByClsid[c.Clsid + (c.Wow64 ? L"|32" : L"|64")] = i;
			// a class in both views once (the 64-bit view's come first)
			if (!c.AppId.empty() && !(c.Wow64 && m_ByClsid.contains(c.Clsid + L"|64")))
				m_ClassesByAppId[c.AppId]++;
		}
	}
	if (rest) {
		m_RestRead = true;
		m_ByLibId.clear();
		for (int i = 0; i < (int)m_TypeLibs.size(); i++) {
			auto& t = m_TypeLibs[i];
			if (t.OverriddenByUser)
				continue;
			m_ByLibId.try_emplace(t.LibId, i);
			m_ByLibId.try_emplace(t.LibId + L"|" + Lower(t.Version), i);
		}
		m_Load.reset();
		GetDlgItem(IDC_CR_REFRESH).EnableWindow(TRUE);
	}
	// the other tabs show the classes too (the proxies, the app IDs' counts)
	if (m_Tab == Tab::Classes ? classes : m_RestRead)
		ShowRows();
	else
		UpdateStatus();
	return 0;
}

LRESULT CComRegistrationDlg::OnSigned(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// the verified rows' text and colors; many arrive at once, so one repaint for those queued
	MSG msg;
	while (::PeekMessage(&msg, m_hWnd, WM_COMREG_SIGNED, WM_COMREG_SIGNED, PM_REMOVE))
		;
	m_List.Invalidate(FALSE);
	return 0;
}

std::wstring CComRegistrationDlg::InView(std::wstring const& file, bool wow64) {
	WCHAR system[MAX_PATH];
	if (!(wow64 ? ::GetSystemWow64Directory(system, _countof(system)) : ::GetSystemDirectory(system, _countof(system))))
		return file;
	if (file.find(L'\\') == std::wstring::npos)
		return std::wstring(system) + L"\\" + file;
	if (wow64) {
		WCHAR native[MAX_PATH];
		auto length = ::GetSystemDirectory(native, _countof(native));
		if (length && file.size() > length && ::_wcsnicmp(file.c_str(), native, length) == 0 && file[length] == L'\\')
			return system + file.substr(length);
	}
	return file;
}

std::wstring CComRegistrationDlg::FileOf(ComClassRegistration const& c) {
	if (c.ServerFile.empty() || c.Type == ComServerType::Service)
		return L"";
	// a 32-bit DLL's System32 is SysWOW64; a local server (started by rpcss) isn't redirected
	return InView(c.ServerFile, c.Wow64 && c.Type != ComServerType::LocalServer);
}

ComClassRegistration const* CComRegistrationDlg::FindClass(std::wstring const& clsid, bool wow64) const {
	auto it = m_ByClsid.find(clsid + (wow64 ? L"|32" : L"|64"));
	return it == m_ByClsid.end() ? nullptr : &m_Classes[it->second];
}

ComTypeLibRegistration const* CComRegistrationDlg::FindTypeLib(std::wstring const& libId, std::wstring const& version) const {
	auto it = m_ByLibId.find(libId + L"|" + Lower(version));
	if (it == m_ByLibId.end())
		it = m_ByLibId.find(libId);
	return it == m_ByLibId.end() ? nullptr : &m_TypeLibs[it->second];
}

CComRegistrationDlg::Concern CComRegistrationDlg::GetConcern(ComClassRegistration const& c) const {
	if (c.ServerWritable || !c.ScriptletUrl.empty() || (!c.Interpreter.empty() && !c.InterpreterRunsSystemDll))
		return Concern::Danger;
	// treated as a class the user registered, or whose server a user can replace
	if (!c.TreatAs.empty())
		if (auto target = FindClass(c.TreatAs, c.Wow64); target && (target->PerUser || target->ServerWritable))
			return Concern::Danger;
	if (!c.RedirectedProgIds.empty())
		return Concern::Override;
	if (auto file = c.ServerMissing ? L"" : FileOf(c); !file.empty())
		if (auto info = m_Signatures.GetResult(file); info && info->Status == SignatureStatus::Invalid)
			return Concern::Danger;
	if (c.OverridesMachine)
		return Concern::Override;
	if (c.PerUser)
		return Concern::PerUser;
	if (c.ServerMissing)
		return Concern::Stale;
	return Concern::None;
}

std::wstring CComRegistrationDlg::GetConcernText(ComClassRegistration const& c) const {
	std::wstring text;
	auto add = [&](std::wstring const& reason) {
		text += (text.empty() ? L"" : L"; ") + reason;
	};
	if (c.ServerWritable)
		add(c.ServerMissing ? L"Missing server a standard user can create" : L"Server a standard user can replace");
	else if (c.ServerMissing)
		add(L"Missing server");
	if (!c.ScriptletUrl.empty())
		add(L"Scriptlet: " + c.ScriptletUrl);
	if (!c.Interpreter.empty() && !c.InterpreterRunsSystemDll)
		add(L"Runs " + c.Interpreter);
	if (auto file = c.ServerMissing ? L"" : FileOf(c); !file.empty())
		if (auto info = m_Signatures.GetResult(file); info && info->Status == SignatureStatus::Invalid)
			add(L"Invalid signature");
	if (!c.TreatAs.empty()) {
		auto target = FindClass(c.TreatAs, c.Wow64);
		if (!target)
			add(L"Treated as an unregistered class");
		else if (target->PerUser)
			add(L"Treated as a per-user class");
		else if (target->ServerWritable)
			add(L"Treated as a class whose server a standard user can replace");
	}
	if (c.ElevationEnabled && (c.ServerWritable || c.ServerMissing))
		add(c.AutoApproved ? L"Elevates without a prompt" : L"Can be elevated");
	if (!c.RedirectedProgIds.empty())
		add(L"User's ProgID points here: " + c.RedirectedProgIds);
	if (c.OverridesMachine)
		add(L"User's class over the machine's");
	else if (c.PerUser)
		add(L"Per-user class");
	return text;
}

CComRegistrationDlg::Concern CComRegistrationDlg::GetConcern(ComInterfaceRegistration const& i, std::wstring* text) const {
	auto concern = Concern::None;
	auto add = [&](PCWSTR reason, Concern level) {
		concern = (std::max)(concern, level);
		if (text)
			*text += (text->empty() ? L"" : L"; ") + std::wstring(reason);
	};
	// a packaged proxy/stub (ProxyStubFile) isn't among the classes
	if (!i.ProxyStub.empty() && i.ProxyStubFile.empty() && m_ClassesRead) {
		auto proxy = FindClass(i.ProxyStub, i.Wow64);
		if (!proxy)
			add(L"Unregistered proxy/stub class", Concern::Stale);
		else {
			if (proxy->ServerWritable)
				add(proxy->ServerMissing ? L"Missing proxy/stub DLL a standard user can create" : L"Proxy/stub DLL a standard user can replace",
					Concern::Danger);
			else if (proxy->ServerMissing)
				add(L"Missing proxy/stub DLL", Concern::Stale);
			if (proxy->PerUser && !i.PerUser)
				add(L"Marshaled by a per-user class", Concern::Danger);
		}
	}
	if (i.ProxyStub == UniversalMarshaler && !i.TypeLib.empty() && !FindTypeLib(i.TypeLib, i.TypeLibVersion))
		add(L"Unregistered type library", Concern::Stale);
	if (i.OverridesMachine)
		add(L"User's interface over the machine's", Concern::Override);
	else if (i.PerUser)
		add(L"Per-user interface", Concern::PerUser);
	return concern;
}

CComRegistrationDlg::Concern CComRegistrationDlg::GetConcern(ComTypeLibRegistration const& t, std::wstring* text) {
	auto concern = Concern::None;
	auto add = [&](std::wstring const& reason, Concern level) {
		concern = (std::max)(concern, level);
		if (text)
			*text += (text->empty() ? L"" : L"; ") + reason;
	};
	for (auto [file, name] : { std::pair{ &t.Win64, L"64-bit" }, std::pair{ &t.Win32, L"32-bit" }, std::pair{ &t.Arm64, L"ARM64" } }) {
		if (file->Moniker)
			add(L"Loading it runs a moniker: " + file->Path, Concern::Danger);
		if (file->Writable)
			add(file->Missing ? std::format(L"Missing {} file a standard user can create", name)
				: std::format(L"{} file a standard user can replace", name), Concern::Danger);
		else if (file->Missing)
			add(std::format(L"Missing {} file", name), Concern::Stale);
	}
	if (t.OverridesMachine)
		add(L"User's library over the machine's", Concern::Override);
	else if (t.PerUser)
		add(L"Per-user library", Concern::PerUser);
	return concern;
}

CComRegistrationDlg::Concern CComRegistrationDlg::GetConcern(ComAppIdRegistration const& a, std::wstring* text) {
	auto concern = ComAppIdConcern::Assess(a);
	if (text)
		*text = std::move(concern.Text);
	switch (concern.Worst) {
		case ComAppIdConcern::Level::Danger: return Concern::Danger;
		case ComAppIdConcern::Level::Warning: return Concern::Override;
		case ComAppIdConcern::Level::Note: return Concern::PerUser;
	}
	return Concern::None;
}

std::wstring CComRegistrationDlg::GetText(ComClassRegistration const& c, Column column, bool verify) {
	switch (column) {
		case Column::Name: return c.Name;
		case Column::Clsid: return c.Clsid;
		case Column::ProgId: return c.ProgId;
		case Column::Type: return ComRegistry::TypeText(c.Type);
		case Column::Server: return c.ServerMissing ? c.Server + L" (missing)" : c.Server;
		case Column::Threading: return c.ThreadingModel;
		case Column::AppId: return c.AppId;
		case Column::AppName: return c.AppIdName;
		case Column::Service: return c.ServiceName;
		case Column::RunAs: return c.RunAs;
		case Column::Registered:
			return RegisteredText(!c.Package.empty(), c.PerUser, c.OverridesMachine, c.OverriddenByUser);
		case Column::Concern: return GetConcernText(c);
		case Column::View: return c.Wow64 ? L"32-bit" : L"64-bit";
		case Column::LastChanged: return TimeText(c.LastWrite);
		case Column::TreatAs:
		{
			if (c.TreatAs.empty())
				return L"";
			auto target = FindClass(c.TreatAs, c.Wow64);
			return target && !target->Name.empty() ? c.TreatAs + L" (" + target->Name + L")" : c.TreatAs;
		}
		case Column::Elevation:
			if (!c.ElevationEnabled)
				return L"";
			return c.AutoApproved ? L"Yes, without a prompt" : L"Yes";
		case Column::Signature:
		{
			auto file = c.ServerMissing ? L"" : FileOf(c);
			if (file.empty())
				return L"";
			auto info = m_Signatures.GetResult(file);
			if (!info) {
				if (!verify)
					return L"";
				m_Signatures.Verify(file);
				return L"Checking...";
			}
			switch (info->Status) {
				case SignatureStatus::Valid: return info->Signer.empty() ? L"Signed" : L"Signed: " + info->Signer;
				case SignatureStatus::NotSigned: return L"Not signed";
				case SignatureStatus::Invalid: return L"Invalid: " + Helpers::GetErrorText(info->Error);
			}
			return L"Can't read: " + Helpers::GetErrorText(info->Error);
		}
		case Column::Package: return c.Package;
	}
	return L"";
}

std::wstring CComRegistrationDlg::GetText(ComInterfaceRegistration const& i, InterfaceColumn column) const {
	switch (column) {
		case InterfaceColumn::Name: return i.Name;
		case InterfaceColumn::Iid: return i.Iid;
		case InterfaceColumn::ProxyStub: return i.ProxyStub;
		case InterfaceColumn::ProxyName:
		{
			if (!i.ProxyStubName.empty())
				return i.ProxyStubName;
			auto proxy = FindClass(i.ProxyStub, i.Wow64);
			return proxy ? proxy->Name : L"";
		}
		case InterfaceColumn::ProxyFile:
		{
			if (!i.ProxyStubFile.empty())
				return i.ProxyStubFile;
			auto proxy = FindClass(i.ProxyStub, i.Wow64);
			return !proxy ? L"" : proxy->ServerMissing ? proxy->Server + L" (missing)" : proxy->Server;
		}
		case InterfaceColumn::Methods: return i.Methods < 0 ? L"" : std::to_wstring(i.Methods);
		case InterfaceColumn::TypeLib: return i.TypeLibVersion.empty() ? i.TypeLib : i.TypeLib + L" " + i.TypeLibVersion;
		case InterfaceColumn::TypeLibName:
		{
			auto lib = i.TypeLib.empty() ? nullptr : FindTypeLib(i.TypeLib, i.TypeLibVersion);
			return lib ? lib->Name : L"";
		}
		case InterfaceColumn::Concern:
		{
			std::wstring text;
			GetConcern(i, &text);
			return text;
		}
		case InterfaceColumn::Registered: return RegisteredText(!i.Package.empty(), i.PerUser, i.OverridesMachine, i.OverriddenByUser);
		case InterfaceColumn::View: return i.Wow64 ? L"32-bit" : L"64-bit";
		case InterfaceColumn::Package: return i.Package;
		case InterfaceColumn::LastChanged: return TimeText(i.LastWrite);
	}
	return L"";
}

std::wstring CComRegistrationDlg::GetText(ComTypeLibRegistration const& t, TypeLibColumn column) const {
	auto file = [](ComTypeLibFile const& f) { return f.Missing ? f.Path + L" (missing)" : f.Path; };
	switch (column) {
		case TypeLibColumn::Name: return t.Name;
		case TypeLibColumn::LibId: return t.LibId;
		case TypeLibColumn::Version: return t.Version;
		case TypeLibColumn::Locale: return LocaleText(t.Locale);
		// an ARM64 library's own path, where there's one, is the 64-bit file of that computer's processes
		case TypeLibColumn::File64: return t.Win64.Path.empty() ? file(t.Arm64) : file(t.Win64);
		case TypeLibColumn::File32: return file(t.Win32);
		case TypeLibColumn::Concern:
		{
			std::wstring text;
			GetConcern(t, &text);
			return text;
		}
		case TypeLibColumn::Flags: return ComRegistry::TypeLibFlagsText(t.Flags);
		case TypeLibColumn::HelpDir: return t.HelpDir;
		case TypeLibColumn::Interop: return t.InteropAssembly;
		case TypeLibColumn::Registered: return RegisteredText(!t.Package.empty(), t.PerUser, t.OverridesMachine, t.OverriddenByUser);
		case TypeLibColumn::Package: return t.Package;
		case TypeLibColumn::LastChanged: return TimeText(t.LastWrite);
	}
	return L"";
}

std::wstring CComRegistrationDlg::GetText(ComAppIdRegistration const& a, AppIdColumn column) const {
	switch (column) {
		case AppIdColumn::Name: return a.Name;
		case AppIdColumn::AppId: return a.AppId;
		case AppIdColumn::RunAs: return a.RunAs;
		case AppIdColumn::Service: return a.ServiceName;
		case AppIdColumn::Surrogate: return !a.Surrogate ? L"" : a.DllSurrogate.empty() ? L"dllhost" : a.DllSurrogate;
		case AppIdColumn::Authentication: return a.AuthenticationLevel < 0 ? L"" : ComSecurity::AuthenticationLevelText(a.AuthenticationLevel);
		case AppIdColumn::Launch: return a.LaunchPermission.empty() ? L"Default" : L"Set";
		case AppIdColumn::Access: return a.AccessPermission.empty() ? L"Default" : L"Set";
		case AppIdColumn::Classes:
		{
			auto it = m_ClassesByAppId.find(a.AppId);
			return it == m_ClassesByAppId.end() ? L"" : std::to_wstring(it->second);
		}
		case AppIdColumn::Executables:
		{
			std::wstring text;
			for (auto& e : a.Executables)
				text += (text.empty() ? L"" : L", ") + e;
			return text;
		}
		case AppIdColumn::RemoteServer: return a.RemoteServerName;
		case AppIdColumn::Concern:
		{
			std::wstring text;
			GetConcern(a, &text);
			return text;
		}
		case AppIdColumn::Registered: return RegisteredText(false, a.PerUser, a.OverridesMachine, a.OverriddenByUser);
		case AppIdColumn::LastChanged: return TimeText(a.LastWrite);
	}
	return L"";
}

int CComRegistrationDlg::GetCount() const {
	switch (m_Tab) {
		case Tab::Interfaces: return (int)m_Interfaces.size();
		case Tab::TypeLibs: return (int)m_TypeLibs.size();
		case Tab::AppIds: return (int)m_AppIds.size();
	}
	return (int)m_Classes.size();
}

std::wstring CComRegistrationDlg::IdOf(int index) const {
	switch (m_Tab) {
		case Tab::Interfaces: return m_Interfaces[index].Iid;
		case Tab::TypeLibs: return m_TypeLibs[index].LibId;
		case Tab::AppIds: return m_AppIds[index].AppId;
	}
	return m_Classes[index].Clsid;
}

std::wstring CComRegistrationDlg::KeyOf(int index) const {
	auto key = [](std::wstring const& id, bool perUser, bool wow64, std::wstring const& package) {
		return id + (perUser ? L"|user" : L"|machine") + (wow64 ? L"|32|" : L"|64|") + package;
	};
	switch (m_Tab) {
		case Tab::Interfaces:
		{
			auto& i = m_Interfaces[index];
			return key(i.Iid, i.PerUser, i.Wow64, i.Package);
		}
		case Tab::TypeLibs:
		{
			auto& t = m_TypeLibs[index];
			return key(std::format(L"{}|{}|{}", t.LibId, t.Version, t.Locale), t.PerUser, false, t.Package);
		}
		case Tab::AppIds: return key(m_AppIds[index].AppId, m_AppIds[index].PerUser, false, L"");
	}
	auto& c = m_Classes[index];
	return key(c.Clsid, c.PerUser, c.Wow64, c.Package);
}

std::wstring CComRegistrationDlg::TextOf(int index, int column, bool verify) {
	switch (m_Tab) {
		case Tab::Interfaces: return GetText(m_Interfaces[index], (InterfaceColumn)column);
		case Tab::TypeLibs: return GetText(m_TypeLibs[index], (TypeLibColumn)column);
		case Tab::AppIds: return GetText(m_AppIds[index], (AppIdColumn)column);
	}
	return GetText(m_Classes[index], (Column)column, verify);
}

std::optional<int64_t> CComRegistrationDlg::NumberOf(int index, int column, bool& isText) const {
	isText = false;
	auto time = [](int64_t t) { return t ? std::optional(t) : std::nullopt; };
	switch (m_Tab) {
		case Tab::Classes:
			if ((Column)column == Column::LastChanged)
				return time(m_Classes[index].LastWrite);
			break;
		case Tab::Interfaces:
		{
			auto& i = m_Interfaces[index];
			if ((InterfaceColumn)column == InterfaceColumn::LastChanged)
				return time(i.LastWrite);
			if ((InterfaceColumn)column == InterfaceColumn::Methods)
				return i.Methods < 0 ? std::nullopt : std::optional<int64_t>(i.Methods);
			break;
		}
		case Tab::TypeLibs:
		{
			auto& t = m_TypeLibs[index];
			if ((TypeLibColumn)column == TypeLibColumn::LastChanged)
				return time(t.LastWrite);
			if ((TypeLibColumn)column == TypeLibColumn::Version) {
				auto version = ComRegistry::ParseTypeLibVersion(t.Version);
				return version ? std::optional<int64_t>((int64_t)version->first << 16 | version->second) : std::nullopt;
			}
			break;
		}
		case Tab::AppIds:
		{
			auto& a = m_AppIds[index];
			if ((AppIdColumn)column == AppIdColumn::LastChanged)
				return time(a.LastWrite);
			if ((AppIdColumn)column == AppIdColumn::Classes) {
				auto it = m_ClassesByAppId.find(a.AppId);
				return it == m_ClassesByAppId.end() ? std::nullopt : std::optional<int64_t>(it->second);
			}
			break;
		}
	}
	isText = true;
	return std::nullopt;
}

CComRegistrationDlg::Concern CComRegistrationDlg::ConcernOf(int index) const {
	switch (m_Tab) {
		case Tab::Interfaces: return GetConcern(m_Interfaces[index]);
		case Tab::TypeLibs: return GetConcern(m_TypeLibs[index]);
		case Tab::AppIds: return GetConcern(m_AppIds[index]);
	}
	return GetConcern(m_Classes[index]);
}

std::wstring CComRegistrationDlg::FilterTextOf(int index) const {
	std::wstring text;
	auto add = [&](std::wstring const& part) {
		if (!part.empty())
			text += part + L"\n";
	};
	switch (m_Tab) {
		case Tab::Classes:
		{
			auto& c = m_Classes[index];
			for (auto part : { &c.Name, &c.Clsid, &c.ProgId, &c.Server, &c.AppId, &c.AppIdName, &c.Package, &c.ScriptletUrl, &c.TreatAs, &c.RedirectedProgIds })
				add(*part);
			break;
		}
		case Tab::Interfaces:
			for (auto column : { InterfaceColumn::Name, InterfaceColumn::Iid, InterfaceColumn::ProxyStub, InterfaceColumn::ProxyName,
				InterfaceColumn::ProxyFile, InterfaceColumn::TypeLib, InterfaceColumn::TypeLibName, InterfaceColumn::Package })
				add(GetText(m_Interfaces[index], column));
			break;
		case Tab::TypeLibs:
			for (auto column : { TypeLibColumn::Name, TypeLibColumn::LibId, TypeLibColumn::File64, TypeLibColumn::File32,
				TypeLibColumn::Interop, TypeLibColumn::Package })
				add(GetText(m_TypeLibs[index], column));
			break;
		case Tab::AppIds:
			for (auto column : { AppIdColumn::Name, AppIdColumn::AppId, AppIdColumn::RunAs, AppIdColumn::Service, AppIdColumn::Surrogate,
				AppIdColumn::Executables, AppIdColumn::RemoteServer })
				add(GetText(m_AppIds[index], column));
			break;
	}
	return Lower(std::move(text));
}

bool CComRegistrationDlg::IsShown(int index, bool machine, bool user, bool wow64, bool suspicious) const {
	auto allowed = [&](auto const& r) {
		if (machine && user)
			return !r.OverriddenByUser;	// HKCR: the user's in its place
		return r.PerUser ? user : machine;	// a package's are the machine's
	};
	switch (m_Tab) {
		case Tab::Classes:
		{
			auto& c = m_Classes[index];
			if (!allowed(c) || (c.Wow64 && !wow64))
				return false;
			if (suspicious && GetConcern(c) == Concern::None) {
				// the unsigned too, once known
				auto file = FileOf(c);
				auto info = file.empty() ? std::nullopt : m_Signatures.GetResult(file);
				return info && info->Status != SignatureStatus::Valid;
			}
			return true;
		}
		case Tab::Interfaces:
			if (!allowed(m_Interfaces[index]) || (m_Interfaces[index].Wow64 && !wow64))
				return false;
			break;
		case Tab::TypeLibs:
			if (!allowed(m_TypeLibs[index]))
				return false;
			break;
		case Tab::AppIds:
			if (!allowed(m_AppIds[index]))
				return false;
			break;
	}
	return !suspicious || ConcernOf(index) != Concern::None;
}

std::wstring CComRegistrationDlg::LocationOf(int index) const {
	auto server = [](ComClassRegistration const& c) { return c.ServerMissing ? L"" : FileOf(c); };
	switch (m_Tab) {
		case Tab::Classes: return server(m_Classes[index]);
		case Tab::Interfaces:
		{
			auto& i = m_Interfaces[index];
			if (!i.ProxyStubFile.empty())
				return i.ProxyStubFile;
			auto proxy = FindClass(i.ProxyStub, i.Wow64);
			return proxy ? server(*proxy) : L"";
		}
		case Tab::TypeLibs:
		{
			auto& t = m_TypeLibs[index];
			for (auto file : { &t.Win64, &t.Arm64, &t.Win32 })
				if (!file->File.empty() && !file->Missing)
					return InView(file->File, file == &t.Win32);
			break;
		}
	}
	return L"";
}

std::wstring CComRegistrationDlg::EditorPathOf(int index) const {
	switch (m_Tab) {
		case Tab::Interfaces:
		{
			auto& i = m_Interfaces[index];
			return ClassesPath(i.Package, i.PerUser, i.Wow64) + L"Interface\\" + i.Iid;
		}
		case Tab::TypeLibs:
		{
			auto& t = m_TypeLibs[index];
			return ClassesPath(t.Package, t.PerUser, false) + L"TypeLib\\" + t.LibId + L"\\" + t.Version;
		}
		case Tab::AppIds: return ClassesPath(L"", m_AppIds[index].PerUser, false) + L"AppID\\" + m_AppIds[index].AppId;
	}
	auto& c = m_Classes[index];
	return ClassesPath(c.Package, c.PerUser, c.Wow64) + (c.Package.empty() ? L"CLSID\\" : L"Class\\") + c.Clsid;
}

void CComRegistrationDlg::KeepSelection() {
	auto selected = GetSelected();
	m_States[(int)m_Tab].Selected = selected < 0 ? L"" : KeyOf(selected);
}

void CComRegistrationDlg::ShowRows() {
	bool wow64 = IsDlgButtonChecked(IDC_CR_32BIT) == BST_CHECKED;
	bool machine = IsDlgButtonChecked(IDC_CR_MACHINE) == BST_CHECKED;
	bool user = IsDlgButtonChecked(IDC_CR_USER) == BST_CHECKED;
	bool suspicious = IsDlgButtonChecked(IDC_CR_SUSPICIOUS) == BST_CHECKED;
	m_Rows.clear();
	for (int i = 0, count = GetCount(); i < count; i++)
		if (IsShown(i, machine, user, wow64, suspicious) && (m_Filter.empty() || FilterTextOf(i).find(m_Filter) != std::wstring::npos))
			m_Rows.push_back(i);
	Sort();
	m_List.SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL);
	m_List.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	auto& selected = m_States[(int)m_Tab].Selected;
	for (int r = 0; r < (int)m_Rows.size() && !selected.empty(); r++)
		if (KeyOf(m_Rows[r]) == selected) {
			m_List.SetItemState(r, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			m_List.EnsureVisible(r, FALSE);
			break;
		}
	m_List.Invalidate();
	UpdateStatus();
}

void CComRegistrationDlg::UpdateStatus() {
	// the counts are HKCR's (each registration once)
	std::wstring status;
	size_t total = 0;
	switch (m_Tab) {
		case Tab::Classes:
		{
			if (!m_ClassesRead) {
				SetDlgItemText(IDC_CR_STATUS, L"Reading the registered classes...");
				return;
			}
			int missing = 0, perUser = 0, overrides = 0, packaged = 0, writable = 0, code = 0;
			for (auto& c : m_Classes) {
				if (c.OverriddenByUser)
					continue;
				total++;
				missing += c.ServerMissing;
				perUser += c.PerUser;
				overrides += c.OverridesMachine;
				packaged += !c.Package.empty();
				writable += c.ServerWritable;
				code += !c.ScriptletUrl.empty() || (!c.Interpreter.empty() && !c.InterpreterRunsSystemDll);
			}
			status = std::format(L"{} classes ({} packaged): {} replaceable by users, {} scripts or interpreters, {} per user ({} over machine), {} missing",
				total, packaged, writable, code, perUser, overrides, missing);
			break;
		}
		case Tab::Interfaces:
		{
			if (!m_RestRead)
				break;
			int perUser = 0, overrides = 0, packaged = 0, libs = 0;
			for (auto& i : m_Interfaces) {
				if (i.OverriddenByUser)
					continue;
				total++;
				perUser += i.PerUser;
				overrides += i.OverridesMachine;
				packaged += !i.Package.empty();
				libs += !i.TypeLib.empty();
			}
			status = std::format(L"{} interfaces ({} packaged): {} with a type library, {} per user ({} over machine)", total, packaged, libs, perUser, overrides);
			break;
		}
		case Tab::TypeLibs:
		{
			if (!m_RestRead)
				break;
			int perUser = 0, overrides = 0, packaged = 0, missing = 0, writable = 0, monikers = 0;
			for (auto& t : m_TypeLibs) {
				if (t.OverriddenByUser)
					continue;
				total++;
				perUser += t.PerUser;
				overrides += t.OverridesMachine;
				packaged += !t.Package.empty();
				missing += t.Win64.Missing || t.Win32.Missing || t.Arm64.Missing;
				writable += t.Win64.Writable || t.Win32.Writable || t.Arm64.Writable;
				monikers += t.Win64.Moniker || t.Win32.Moniker || t.Arm64.Moniker;
			}
			status = std::format(L"{} type libraries ({} packaged): {} replaceable by users, {} monikers, {} per user ({} over machine), {} missing",
				total, packaged, writable, monikers, perUser, overrides, missing);
			break;
		}
		case Tab::AppIds:
		{
			if (!m_RestRead)
				break;
			int none = 0, broad = 0, stored = 0, perUser = 0;
			for (auto& a : m_AppIds) {
				if (a.OverriddenByUser)
					continue;
				total++;
				none += a.AuthenticationLevel == 1;
				broad += ComSecurity::GrantsBroadRemote(a.LaunchPermission, true) || ComSecurity::GrantsBroadRemote(a.AccessPermission, false);
				stored += ComAppIdConcern::IsStoredAccount(a.RunAs);
				perUser += a.PerUser;
			}
			status = std::format(L"{} app IDs: {} without authentication, {} with remote rights for anyone, {} with a stored account, {} per user",
				total, none, broad, stored, perUser);
			break;
		}
	}
	if (status.empty())
		status = L"Reading the interfaces, type libraries and app IDs...";
	else {
		if (m_Rows.size() != total)
			status += std::format(L"; {} shown", m_Rows.size());
		if (m_Load)
			status += m_RestRead ? L" (refreshing...)" : L" (reading the other tabs...)";
	}
	SetDlgItemText(IDC_CR_STATUS, status.c_str());
}

void CComRegistrationDlg::Sort() {
	auto& state = m_States[(int)m_Tab];
	bool isText = true;
	if (!m_Rows.empty())
		NumberOf(m_Rows[0], state.SortColumn, isText);
	if (!isText) {
		// numbers, versions and times; those without one (a packaged registration has no time) last
		std::ranges::stable_sort(m_Rows, [&](int a, int b) {
			bool text;
			auto x = NumberOf(a, state.SortColumn, text), y = NumberOf(b, state.SortColumn, text);
			if (x.has_value() != y.has_value())
				return x.has_value();
			return state.SortAscending ? x < y : x > y;
			});
		return;
	}
	// each row's text once (not twice per comparison)
	std::vector<std::pair<std::wstring, int>> texts;
	texts.reserve(m_Rows.size());
	for (auto i : m_Rows)
		texts.push_back({ TextOf(i, state.SortColumn), i });
	std::ranges::stable_sort(texts, [&](auto const& a, auto const& b) {
		// empty values last whichever the direction (a thousand classes have no name)
		if (a.first.empty() != b.first.empty())
			return b.first.empty();
		int result = ::_wcsicmp(a.first.c_str(), b.first.c_str());
		if (result == 0)
			result = ::_wcsicmp(IdOf(a.second).c_str(), IdOf(b.second).c_str());
		return state.SortAscending ? result < 0 : result > 0;
		});
	for (size_t r = 0; r < texts.size(); r++)
		m_Rows[r] = texts[r].second;
}

LRESULT CComRegistrationDlg::OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto di = reinterpret_cast<NMLVDISPINFO*>(hdr);
	auto& item = di->item;
	if (item.iItem < 0 || item.iItem >= (int)m_Rows.size())
		return 0;
	int index = m_Rows[item.iItem];
	if (item.mask & LVIF_IMAGE)
		item.iImage = item.iSubItem == 0 ? ImageOf(index) : -1;
	if (item.mask & LVIF_TEXT) {
		auto text = TextOf(index, item.iSubItem, true);
		wcsncpy_s(item.pszText, item.cchTextMax, text.c_str(), _TRUNCATE);
	}
	return 0;
}

LRESULT CComRegistrationDlg::OnColumnClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto lv = reinterpret_cast<NMLISTVIEW*>(hdr);
	auto& state = m_States[(int)m_Tab];
	KeepSelection();
	if (lv->iSubItem == state.SortColumn)
		state.SortAscending = !state.SortAscending;
	else {
		state.SortColumn = lv->iSubItem;
		// the newest and the largest first
		bool isText = true;
		if (!m_Rows.empty())
			NumberOf(m_Rows[0], state.SortColumn, isText);
		state.SortAscending = isText;
	}
	ShowRows();
	return 0;
}

LRESULT CComRegistrationDlg::OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
	auto cd = reinterpret_cast<NMLVCUSTOMDRAW*>(hdr);
	switch (cd->nmcd.dwDrawStage) {
		case CDDS_PREPAINT:
			return CDRF_NOTIFYITEMDRAW;
		case CDDS_ITEMPREPAINT:
		{
			auto row = (size_t)cd->nmcd.dwItemSpec;
			if (row >= m_Rows.size())
				break;
			bool dark = WTLHelper::IsDarkMode();
			switch (ConcernOf(m_Rows[row])) {
				case Concern::Danger: cd->clrTextBk = dark ? RGB(128, 0, 0) : RGB(255, 160, 160); break;
				case Concern::Stale:
					// a leftover: gray text on the list's own background
					cd->clrText = dark ? RGB(128, 128, 128) : RGB(128, 128, 128);
					return CDRF_NEWFONT;
				case Concern::Override: cd->clrTextBk = dark ? RGB(140, 70, 0) : RGB(255, 200, 120); break;
				case Concern::PerUser: cd->clrTextBk = dark ? RGB(100, 90, 0) : RGB(255, 255, 160); break;
				default: return CDRF_DODEFAULT;
			}
			cd->clrText = dark ? RGB(255, 255, 255) : RGB(0, 0, 0);
			break;
		}
	}
	return CDRF_DODEFAULT;
}

int CComRegistrationDlg::GetSelected() const {
	int row = m_List.GetNextItem(-1, LVNI_FOCUSED | LVNI_SELECTED);
	if (row < 0)
		row = m_List.GetNextItem(-1, LVNI_SELECTED);
	return row >= 0 && row < (int)m_Rows.size() ? m_Rows[row] : -1;
}

LRESULT CComRegistrationDlg::OnContextMenu(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam, BOOL& bHandled) {
	if ((HWND)wParam != m_List.m_hWnd) {
		bHandled = FALSE;
		return 0;
	}
	POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	if (pt.x == -1 && pt.y == -1) {
		// from the keyboard: at the focused row
		RECT rc{};
		int row = m_List.GetNextItem(-1, LVNI_FOCUSED);
		if (row >= 0 && m_List.GetItemRect(row, &rc, LVIR_LABEL))
			pt = { rc.left, rc.bottom };
		m_List.ClientToScreen(&pt);
	}
	auto index = GetSelected();
	bool file = index >= 0 && !LocationOf(index).empty();
	// the permissions: the app ID's, else the machine's defaults (a packaged class's aren't in the registry)
	bool hasPermissions = m_Tab == Tab::Classes || m_Tab == Tab::AppIds;
	bool permissions = false, launch = true, access = true;
	if (index >= 0 && m_Tab == Tab::Classes) {
		auto& c = m_Classes[index];
		permissions = c.Package.empty();
		launch = c.HasLaunchPermission;
		access = c.HasAccessPermission;
	}
	else if (index >= 0 && m_Tab == Tab::AppIds) {
		permissions = true;
		launch = !m_AppIds[index].LaunchPermission.empty();
		access = !m_AppIds[index].AccessPermission.empty();
	}
	CMenu menu;
	menu.CreatePopupMenu();
	if (m_Tab != Tab::AppIds)
		menu.AppendMenu(MF_STRING | (file ? 0 : MF_GRAYED), ID_COMREG_OPENLOCATION, L"Open File &Location");
	menu.AppendMenu(MF_STRING | (index >= 0 ? 0 : MF_GRAYED), ID_COMREG_OPENKEY, L"Open in &Registry Editor");
	menu.AppendMenu(MF_SEPARATOR);
	if (hasPermissions) {
		menu.AppendMenu(MF_STRING | (permissions ? 0 : MF_GRAYED), ID_COMREG_LAUNCHPERMISSIONS,
			launch ? L"La&unch Permissions..." : L"La&unch Permissions (default)...");
		menu.AppendMenu(MF_STRING | (permissions ? 0 : MF_GRAYED), ID_COMREG_ACCESSPERMISSIONS,
			access ? L"&Access Permissions..." : L"&Access Permissions (default)...");
		menu.AppendMenu(MF_SEPARATOR);
	}
	static const PCWSTR copyId[] = { L"Copy CLS&ID", L"Copy I&ID", L"Copy LIB&ID", L"Copy App &ID" };
	static_assert(_countof(copyId) == (int)Tab::_Count);
	menu.AppendMenu(MF_STRING, IDC_CR_COPY, m_List.GetSelectedCount() ? L"&Copy" : L"&Copy All");
	menu.AppendMenu(MF_STRING | (index >= 0 ? 0 : MF_GRAYED), ID_COMREG_COPYCLSID, copyId[(int)m_Tab]);
	auto id = (UINT)::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, m_hWnd, nullptr);
	if (id)
		PostMessage(WM_COMMAND, id);
	return 0;
}

LRESULT CComRegistrationDlg::OnDoubleClick(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
	BOOL handled;
	return OnOpenKey(0, 0, nullptr, handled);
}

LRESULT CComRegistrationDlg::OnOpenLocation(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto index = GetSelected();
	auto file = index >= 0 ? LocationOf(index) : L"";
	if (file.empty())
		return 0;
	// Explorer with the file selected
	auto args = L"/select,\"" + file + L"\"";
	::ShellExecute(m_hWnd, nullptr, L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
	return 0;
}

LRESULT CComRegistrationDlg::OnOpenKey(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	if (auto index = GetSelected(); index >= 0)
		OpenRegistryEditor(m_hWnd, EditorPathOf(index));
	return 0;
}

LRESULT CComRegistrationDlg::OnPermissions(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	auto index = GetSelected();
	if (index < 0 || (m_Tab != Tab::Classes && m_Tab != Tab::AppIds))
		return 0;
	bool launch = wID == ID_COMREG_LAUNCHPERMISSIONS;
	bool isDefault = false;
	std::vector<uint8_t> sd;
	std::wstring name;	// the editor's title is "Permissions for <name>"
	if (m_Tab == Tab::Classes) {
		auto& c = m_Classes[index];
		if (!c.Package.empty())
			return 0;
		sd = ComRegistry::GetPermission(c.AppId, launch, c.Wow64, isDefault);
		name = !c.AppIdName.empty() ? c.AppIdName : !c.AppId.empty() ? c.AppId : c.Name.empty() ? c.Clsid : c.Name;
	}
	else {
		// this hive's own (GetPermission would read HKCR's)
		auto& a = m_AppIds[index];
		sd = launch ? a.LaunchPermission : a.AccessPermission;
		if (sd.empty())
			sd = ComRegistry::GetPermission(L"", launch, false, isDefault);
		name = a.Name.empty() ? a.AppId : a.Name;
	}
	if (sd.empty()) {
		AtlMessageBox(m_hWnd, launch
			? L"Neither the app ID nor the machine (DefaultLaunchPermission) sets launch permissions: COM's built-in defaults apply."
			: L"Neither the app ID nor the machine (DefaultAccessPermission) sets access permissions: COM's built-in defaults apply.",
			IDR_MAINFRAME, MB_ICONINFORMATION);
		return 0;
	}
	name = isDefault ? std::wstring(launch ? L"the Machine's Default Launch" : L"the Machine's Default Access")
		: name + (launch ? L" (Launch)" : L" (Access)");
	ShowComPermissions(m_hWnd, std::move(sd), std::move(name), launch);
	return 0;
}

LRESULT CComRegistrationDlg::OnFilterChanged(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CString text;
	GetDlgItemText(IDC_CR_FILTER, text);
	m_Filter = Lower((PCWSTR)text);
	KeepSelection();
	ShowRows();
	return 0;
}

LRESULT CComRegistrationDlg::OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	Load();
	return 0;
}

std::vector<std::vector<std::wstring>> CComRegistrationDlg::GetExportRows(bool selectedOnly) {
	// the header's order (the user may have dragged columns)
	int count = (int)ColumnsOf(m_Tab).size();
	std::vector<int> order(count);
	m_List.GetHeader().GetOrderArray(count, order.data());
	std::vector<std::vector<std::wstring>> rows;
	auto& header = rows.emplace_back();
	for (auto c : order) {
		header.push_back(ColumnsOf(m_Tab)[c].Name);
	}
	for (int r = 0; r < (int)m_Rows.size(); r++) {
		if (selectedOnly && !(m_List.GetItemState(r, LVIS_SELECTED) & LVIS_SELECTED))
			continue;
		auto& row = rows.emplace_back();
		for (auto c : order)
			row.push_back(TextOf(m_Rows[r], c));
	}
	return rows;
}

LRESULT CComRegistrationDlg::OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// the selected rows, else every row shown; the column names first
	ClipboardHelper::CopyText(m_hWnd, ListExport::ToText(GetExportRows(m_List.GetSelectedCount() > 0)).c_str());
	return 0;
}

LRESULT CComRegistrationDlg::OnSave(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	// every row shown (as filtered and sorted), as File > Export List saves a tab's
	auto rows = GetExportRows(false);
	SuspendResumeHook sr;
	static const PCWSTR names[] = { L"COM Classes.csv", L"COM Interfaces.csv", L"COM Type Libraries.csv", L"COM App IDs.csv" };
	static_assert(_countof(names) == (int)Tab::_Count);
	CSimpleFileDialog dlg(FALSE, L"csv", names[(int)m_Tab], OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER,
		L"CSV Files (*.csv)\0*.csv\0Text Files, Tab Separated (*.txt)\0*.txt\0", m_hWnd);
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	std::wstring path = dlg.m_szFileName;
	bool tabs = dlg.m_ofn.nFilterIndex == 2;
	if (!ListExport::Save(path, tabs ? ListExport::ToText(rows) : ListExport::ToCsv(rows))) {
		AtlMessageBox(m_hWnd, std::format(L"Failed to write {}: {}", path, Helpers::GetErrorText(::GetLastError())).c_str(),
			IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	SetDlgItemText(IDC_CR_STATUS, std::format(L"{} rows saved to {}", rows.size() - 1, path).c_str());
	return 0;
}

LRESULT CComRegistrationDlg::OnCopyId(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	std::wstring text;
	for (int r = m_List.GetNextItem(-1, LVNI_SELECTED); r >= 0; r = m_List.GetNextItem(r, LVNI_SELECTED))
		text += IdOf(m_Rows[r]) + L"\r\n";
	if (!text.empty())
		ClipboardHelper::CopyText(m_hWnd, text.c_str());
	return 0;
}

LRESULT CComRegistrationDlg::OnClose(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	EndDialog(wID);
	return 0;
}
