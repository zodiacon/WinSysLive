#pragma once

#include <ResizablePropertySheet.h>
#include <IconPropertySheet.h>
#include <thread>
#include <WinSys/Wsl.h>
#include "SectionList.h"
#include "resource.h"

//
// What a distribution's property sheet starts with, copied from the WSL tab on the UI thread
//
struct WslDistroProperties {
	WinSys::WslDistro Distro;
	bool Running{ false };
	// the WSL tab's last frame's numbers for a running one (0: none)
	int Processes{ 0 };
	uint32_t Threads{ 0 };
};

//
// The General page of a distribution's sheet: its registry entry (WSL version, location, disk image and its size, the
// default user, WSL's flags), what's inside a running one (release, kernel, init, processors, memory, the root file
// system's use, read once by WinSys WslDistros::GetDetails on a thread: asking a stopped one would start it), its
// /etc/wsl.conf and the user's .wslconfig, which every distribution shares; Refresh reads them again, Copy All copies
// the list.
//
class CWslDistroPage : public CPropertyPageImpl<CWslDistroPage> {
public:
	// an empty page: the controls are made here
	enum { IDD = IDD_PROC_THREADS };

	explicit CWslDistroPage(WslDistroProperties const& props);

	BEGIN_MSG_MAP(CWslDistroPage)
		REFLECT_SECTION_LIST(m_List)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_DETAILS, OnDetails)
		COMMAND_ID_HANDLER(IdRefresh, OnRefresh)
		COMMAND_ID_HANDLER(IdCopy, OnCopy)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslDistroPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdList = 100, IdStatus, IdRefresh, IdCopy };
	static constexpr UINT WM_DETAILS = WM_APP + 1;	// lParam: a new DetailsResult, the receiver's to delete

	struct DetailsResult {
		bool Ok{ false };
		WinSys::WslDistroDetails Details;
		std::wstring Error;
	};

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled);
	LRESULT OnDetails(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	// reads the details on a thread (a running distribution's), and .wslconfig and the disk image's size here
	void Read();
	void Fill();

	WslDistroProperties m_Props;
	std::optional<WinSys::WslDistroDetails> m_Details;
	std::optional<std::wstring> m_WslConfig;
	uint64_t m_ImageSize{ 0 };
	bool m_Reading{ false };
	std::jthread m_Reader;
	CSectionList m_List;
	CStatic m_Status;
	CButton m_Refresh, m_Copy;
};

class CWslDistroSheet :
	public CIconPropertySheetImpl<CWslDistroSheet, CResizablePropertySheetImpl<CWslDistroSheet>> {
	using BaseSheet = CIconPropertySheetImpl<CWslDistroSheet, CResizablePropertySheetImpl<CWslDistroSheet>>;
public:
	explicit CWslDistroSheet(WslDistroProperties props);

	void OnSheetInitialized();

	BEGIN_MSG_MAP(CWslDistroSheet)
		CHAIN_MSG_MAP(BaseSheet)
	END_MSG_MAP()

private:
	WslDistroProperties m_Props;
	std::wstring m_Title;
	CIcon m_Icon, m_SmallIcon;
	std::unique_ptr<CWslDistroPage> m_General;
};

// opens the sheet on a thread of its own (SheetThread, as the process sheets)
void ShowWslDistroProperties(WslDistroProperties props);
