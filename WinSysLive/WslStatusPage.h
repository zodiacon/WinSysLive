#pragma once

#include <WinSys/Wsl.h>
#include "SectionList.h"
#include "resource.h"

//
// The Status page of a Linux process's property sheet: /proc/<pid>/status (WinSys WslDetails::Status) read for its
// security and the rest, in sections: credentials (the real, effective, saved and file system user and group IDs, the
// users named from the distribution's /etc/passwd; the supplementary groups, the umask), capabilities (the effective,
// permitted, inheritable, bounding and ambient sets, each its mask, count and names), restrictions (no_new_privs,
// seccomp and its filters, the speculation mitigations), signals (queued, pending, blocked, ignored and caught, by name),
// scheduling (the processors and memory nodes allowed, the context switches) and namespaces (its IDs in each nested PID
// namespace), then every field as the kernel writes it. Asked for while it's shown; Copy All. Once the process is
// gone, its last values stay.
//
class CWslStatusPage : public CPropertyPageImpl<CWslStatusPage> {
public:
	enum { IDD = IDD_PROC_THREADS };

	CWslStatusPage();

	// users: the distribution's user names by ID (nullptr: none known)
	void Update(WinSys::WslDetails const& details, std::unordered_map<uint32_t, std::wstring> const* users);
	void SetExited();

	BEGIN_MSG_MAP(CWslStatusPage)
		REFLECT_SECTION_LIST(m_List)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		COMMAND_ID_HANDLER(IdCopy, OnCopy)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslStatusPage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

	// the rows for a status (apart for the tests)
	[[nodiscard]] static std::vector<SectionRow> MakeRows(WinSys::WslDetails const& details, std::unordered_map<uint32_t, std::wstring> const* users);

private:
	enum { IdList = 100, IdStatus, IdCopy };

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnCopy(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	void ShowStatus();

	std::vector<SectionRow> m_Rows;
	bool m_Read{ false }, m_Exited{ false };
	WinSys::WslAccess m_Access{ WinSys::WslAccess::Ok };
	CSectionList m_List;
	CStatic m_Status;
	CButton m_Copy;
};
