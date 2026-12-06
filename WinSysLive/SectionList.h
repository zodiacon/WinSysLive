#pragma once

#include <WTLHelper.h>
#include <ClipboardHelper.h>
#include <DpiHelper.h>

struct SectionRow {
	std::wstring Name, Value;
	bool Header{ false };	// a section's title: bold and shaded, its Value empty
};

//
// A Property and Value list in sections, as the WSL sheets' General pages have it: an owner-data report list whose
// sections' titles are bold and shaded (as the Statistics page has them), Ctrl+C copies the selected row and Text gives
// them all ("[Section]", then "Name<tab>Value" lines). The parent forwards the list's notifications with
// REFLECT_SECTION_LIST(member), and calls FitValueColumn after sizing it.
//
class CSectionList : public CWindowImpl<CSectionList, CListViewCtrl> {
public:
	DECLARE_WND_SUPERCLASS(nullptr, CListViewCtrl::GetWndClassName())

	HWND Create(HWND parent, UINT id, int nameWidth = 150) {
		auto hWnd = CWindowImpl::Create(parent, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | LVS_REPORT
			| LVS_OWNERDATA | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | LVS_SINGLESEL, 0, id);
		if (!hWnd)
			return nullptr;
		SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
		InsertColumn(0, L"Property", LVCFMT_LEFT, DpiHelper::Scale(nameWidth, hWnd));
		InsertColumn(1, L"Value", LVCFMT_LEFT, DpiHelper::Scale(380, hWnd));
		return hWnd;
	}

	void SetRows(std::vector<SectionRow> rows) {
		m_Rows = std::move(rows);
		SetItemCountEx((int)m_Rows.size(), LVSICF_NOSCROLL | LVSICF_NOINVALIDATEALL);
		Invalidate();
	}

	std::vector<SectionRow> const& GetRows() const {
		return m_Rows;
	}

	static std::wstring RowText(SectionRow const& r) {
		return r.Header ? L"[" + r.Name + L"]" : r.Name + L"\t" + r.Value;
	}

	std::wstring Text() const {
		std::wstring text;
		for (auto& r : m_Rows)
			text += RowText(r) + L"\r\n";
		return text;
	}

	// the Value column takes the rest of the width
	void FitValueColumn() {
		CRect client;
		GetClientRect(&client);
		SetColumnWidth(1, (std::max)(client.Width() - GetColumnWidth(0), DpiHelper::Scale(100, m_hWnd)));
	}

	BEGIN_MSG_MAP(CSectionList)
		REFLECTED_NOTIFY_CODE_HANDLER(LVN_GETDISPINFO, OnGetDispInfo)
		REFLECTED_NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnCustomDraw)
		REFLECTED_NOTIFY_CODE_HANDLER(LVN_KEYDOWN, OnKeyDown)
	END_MSG_MAP()

private:
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
		auto& item = reinterpret_cast<NMLVDISPINFO*>(hdr)->item;
		if ((item.mask & LVIF_TEXT) && item.iItem < (int)m_Rows.size()) {
			auto& r = m_Rows[item.iItem];
			::StringCchCopy(item.pszText, item.cchTextMax, (item.iSubItem == 0 ? r.Name : r.Value).c_str());
		}
		return 0;
	}

	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
		auto cd = reinterpret_cast<NMLVCUSTOMDRAW*>(hdr);
		switch (cd->nmcd.dwDrawStage) {
			case CDDS_PREPAINT:
				// the list's font changes with the DPI: the bold one follows
				if (auto font = GetFont(); font != m_BoldFrom) {
					m_BoldFrom = font;
					LOGFONT lf;
					CFontHandle(font).GetLogFont(&lf);
					lf.lfWeight = FW_BOLD;
					if (!m_BoldFont.IsNull())
						m_BoldFont.DeleteObject();
					m_BoldFont.CreateFontIndirect(&lf);
				}
				return CDRF_NOTIFYITEMDRAW;
			case CDDS_ITEMPREPAINT:
			{
				auto row = (size_t)cd->nmcd.dwItemSpec;
				if (row < m_Rows.size() && m_Rows[row].Header) {
					bool dark = WTLHelper::IsDarkMode();
					cd->clrTextBk = dark ? RGB(60, 64, 72) : RGB(225, 232, 242);
					::SelectObject(cd->nmcd.hdc, m_BoldFont);
					return CDRF_NEWFONT;
				}
				break;
			}
		}
		return CDRF_DODEFAULT;
	}

	LRESULT OnKeyDown(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
		// Ctrl+C: the selected row (a sheet has no accelerators)
		auto kd = reinterpret_cast<NMLVKEYDOWN*>(hdr);
		if (kd->wVKey == 'C' && ::GetKeyState(VK_CONTROL) < 0)
			if (int row = GetSelectedIndex(); row >= 0 && row < (int)m_Rows.size())
				ClipboardHelper::CopyText(m_hWnd, RowText(m_Rows[row]).c_str());
		return 0;
	}

	std::vector<SectionRow> m_Rows;
	CFont m_BoldFont;
	HFONT m_BoldFrom{ nullptr };
};

// in the parent's message map, first: the list's own notifications go back to it (a property page's others, the
// sheet's PSN_* among them, stay its own)
#define REFLECT_SECTION_LIST(list) \
	if (uMsg == WM_NOTIFY && (list).m_hWnd && reinterpret_cast<LPNMHDR>(lParam)->hwndFrom == (list).m_hWnd) { \
		lResult = (list).SendMessage(OCM__BASE + uMsg, wParam, lParam); \
		return TRUE; \
	}
