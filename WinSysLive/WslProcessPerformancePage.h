#pragma once

#include <deque>
#include <GraphControl/include/GraphControl.h>
#include "resource.h"

// a Linux process's values at one of its sheet's frames
struct WslProcessSample {
	float Cpu{ 0 }, Kernel{ 0 };	// percent of the WSL 2 VM's processors: all, and in the kernel (system time)
	uint64_t Resident{ 0 }, Private{ 0 }, Virtual{ 0 };	// bytes; Private: RssAnon
	uint32_t Threads{ 0 };
};

//
// The Performance page of a Linux process's property sheet: graphs of its CPU (all and kernel time, of the WSL 2 VM's
// processors), its memory (resident and private), its virtual size and its threads, from the samples the sheet takes
// at each frame since it opened (the WSL tab keeps no history per process), the last Capacity; the latest values in
// a line below. Kept while the page isn't shown, so it starts with them.
//
class CWslProcessPerformancePage : public CPropertyPageImpl<CWslProcessPerformancePage> {
public:
	enum { IDD = IDD_PROC_THREADS };
	static constexpr size_t Capacity = 120;

	explicit CWslProcessPerformancePage(int updateInterval);

	void Push(WslProcessSample const& sample);
	void SetExited();

	BEGIN_MSG_MAP(CWslProcessPerformancePage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		CHAIN_MSG_MAP(CPropertyPageImpl<CWslProcessPerformancePage>)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	enum { IdText = 100 };

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	void Show(WslProcessSample const& sample);
	void ShowText();
	void Layout(int cx, int cy);

	int m_Interval;
	std::deque<WslProcessSample> m_Samples;
	bool m_Exited{ false };
	GraphCtrl::CGraphControl m_Cpu, m_Memory, m_Virtual, m_Threads;
	CStatic m_Text;
};
