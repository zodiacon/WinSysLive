#pragma once

#include <span>
#include <thread>
#include <unordered_set>
#include <TreeListView/include/TreeListView.h>
#include <ClipboardHelper.h>
#include <ListViewhelper.h>
#include "ViewBase.h"
#include "WslDistroProperties.h"
#include "resource.h"

//
// The pages of a distribution's sheet that show a hierarchy with its processes (CWslCgroupsPage, CWslPidNamespacesPage):
// a TreeListView of nodes, each with its own processes under it before its child nodes (Show Processes), read on a thread
// when the page is first shown and by Refresh, which keeps the selection and the collapsed nodes; sorted by any column
// within each node. A double click on a process, or Go to Process, selects it in the WSL tab.
// TNode has Parent (its parent's index, before its own; -1 for a root) and Processes. T provides:
//	static constexpr UINT NodeIcon;
//	static constexpr PCWSTR SubjectText;	// in the status: Reading the <control groups>...
//	static constexpr PCWSTR CopyKeyText;	// the menu's item that copies KeyOf
//	static std::span<WslTreeColumn const> Columns();
//	static bool Query(std::wstring const& distro, std::vector<TNode>& nodes, std::wstring& error);	// on the thread
//	static std::wstring KeyOf(TNode const& node);	// what's the same node from one read to the next
//	static uint32_t PidOf(process);	// a process's PID in the distribution
//	static bool IsMuted(TNode const& node);
//	std::wstring GetNodeText(TNode const& node, int column) const;
//	std::wstring GetProcessText(process, int column) const;
//	int CompareNodes(TNode const& n1, TNode const& n2, int column) const;	// 0: by KeyOf
//	int CompareProcesses(process, process, int column) const;	// 0: by PID
//	std::wstring StatusText() const;	// after a read
//
struct WslTreeColumn {
	PCWSTR Name;
	int Width, Format;
};

template<typename T, typename TNode>
class CWslTreePage : public CPropertyPageImpl<T> {
	using Base = CPropertyPageImpl<T>;
public:
	// an empty page: the controls are made here
	enum { IDD = IDD_PROC_THREADS };

	// CPropertyPageImpl (_WTL_NEW_PAGE_NOTIFY_HANDLERS, WTL's default): 0 allows the activation
	int OnSetActive() {
		// read when first shown: the General page alone needn't ask
		if (!m_Read) {
			m_Read = true;
			Read();
		}
		return 0;
	}

	BEGIN_MSG_MAP(CWslTreePage)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_READ, OnRead)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		COMMAND_ID_HANDLER(IdShowProcesses, OnShowProcesses)
		COMMAND_ID_HANDLER(IdGoTo, OnGoTo)
		COMMAND_ID_HANDLER(IdRefresh, OnRefresh)
		NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnCustomDraw)
		NOTIFY_CODE_HANDLER(NM_RCLICK, OnRightClick)
		NOTIFY_CODE_HANDLER(TLVN_GETDISPINFO, OnGetDispInfo)
		NOTIFY_CODE_HANDLER(TLVN_SELCHANGED, OnSelChanged)
		NOTIFY_CODE_HANDLER(TLVN_ACTIVATE, OnActivate)
		NOTIFY_CODE_HANDLER(TLVN_SORT, OnSort)
		CHAIN_MSG_MAP(Base)
	END_MSG_MAP()

// Handler prototypes (uncomment arguments if needed):
//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

protected:
	CWslTreePage(WslDistroProperties const& props, PCWSTR title) : m_Props(props) {
		this->m_psp.dwFlags |= PSP_USETITLE | PSP_USEICONID;
		this->m_psp.pszTitle = title;
		this->m_psp.pszIcon = MAKEINTRESOURCE(T::NodeIcon);
	}

	template<typename V>
	static int Compare(V const& a, V const& b) {
		return a < b ? -1 : b < a ? 1 : 0;
	}

	std::vector<TNode> m_Nodes;

private:
	using Process = typename decltype(TNode::Processes)::value_type;

	enum { IdTree = 100, IdStatus, IdShowProcesses, IdGoTo, IdRefresh };
	static constexpr UINT WM_READ = WM_APP + 1;	// lParam: a new Result, the receiver's to delete

	struct Result {
		bool Ok{ false };
		std::vector<TNode> Nodes;
		std::wstring Error;
	};
	// a node, or a process of one
	struct Row {
		size_t Node{ 0 };
		int Process{ -1 };	// index in the node's
	};

	T const& Derived() const {
		return static_cast<T const&>(*this);
	}

	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
		HWND hWnd = this->m_hWnd;
		auto font = this->GetFont();
		auto dpi = ::GetDpiForWindow(hWnd);
		auto rcDefault = CWindow::rcDefault;
		m_Tree.Create(hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_TABSTOP, 0, IdTree);
		m_Tree.SetCallbackMode(true);
		m_Tree.SetExtendedStyle(m_Tree.GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
		SuspendHookWhilePainting(m_Tree.GetListCtrl());
		// the nodes' and the processes' icons, in the order Fill uses
		int size = ::GetSystemMetricsForDpi(SM_CXSMICON, dpi);
		m_Images.Create(size, size, ILC_COLOR32 | ILC_MASK, 2, 1);
		for (UINT id : { T::NodeIcon, (UINT)IDI_PROCESS }) {
			CIcon icon;
			::LoadIconWithScaleDown(_Module.GetResourceInstance(), MAKEINTRESOURCE(id), size, size, &icon.m_hIcon);
			m_Images.AddIcon(icon);
		}
		m_Tree.GetListCtrl().ModifyStyle(0, LVS_SHAREIMAGELISTS);
		m_Tree.SetImageList(m_Images, LVSIL_SMALL);
		int i = 0;
		for (auto& c : T::Columns()) {
			m_Tree.InsertColumn(i, c.Name, ::MulDiv(c.Width, dpi, 96), c.Format);
			m_Tree.SetColumnSortable(i++, true);
		}
		m_Tree.SetSortColumn(m_SortColumn, 1);
		// the TreeListView doesn't scale its column widths to a new DPI
		ListViewHelper::EnableColumnDpiScaling(m_Tree.GetListCtrl());

		m_ShowProcesses.Create(hWnd, rcDefault, L"&Show Processes", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, IdShowProcesses);
		m_ShowProcesses.SetCheck(BST_CHECKED);
		m_Status.Create(hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, IdStatus);
		m_GoTo.Create(hWnd, rcDefault, L"&Go to Process", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdGoTo);
		m_Refresh.Create(hWnd, rcDefault, L"&Refresh", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, IdRefresh);
		for (HWND h : { m_ShowProcesses.m_hWnd, m_Status.m_hWnd, m_GoTo.m_hWnd, m_Refresh.m_hWnd })
			CWindow(h).SetFont(font);
		if (!m_Props.Running)
			m_Status.SetWindowText((std::wstring(L"Not running: start it to see its ") + T::SubjectText + L".").c_str());
		UpdateButtons();
		// the page's WM_SIZE came before its controls were made
		CRect rc;
		this->GetClientRect(&rc);
		BOOL handled;
		OnSize(WM_SIZE, 0, MAKELPARAM(rc.Width(), rc.Height()), handled);
		return TRUE;
	}

	LRESULT OnSize(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
		if (!m_Tree.IsWindow())
			return 0;
		int cx = GET_X_LPARAM(lParam), cy = GET_Y_LPARAM(lParam);
		// the other pages' margins and buttons, in dialog units
		CRect units(7, 60, 14, 4), check(0, 0, 70, 0);
		this->MapDialogRect(&units);
		this->MapDialogRect(&check);
		int margin = units.left, bw = units.top, bh = units.right, gap = units.bottom;
		int y = cy - margin - bh;
		// all at once and without their old pixels, which would be left on the controls next to them
		auto hdwp = ::BeginDeferWindowPos(5);
		auto move = [&](HWND hWnd, int left, int top, int width, int height) {
			if (hdwp)
				hdwp = ::DeferWindowPos(hdwp, hWnd, nullptr, left, top, (std::max)(0, width), (std::max)(0, height),
					SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
		};
		move(m_Tree, margin, margin, cx - 2 * margin, y - 2 * gap - margin);
		int x = cx - margin - bw;
		for (HWND h : { m_Refresh.m_hWnd, m_GoTo.m_hWnd }) {
			move(h, x, y, bw, bh);
			x -= bw + gap;
		}
		move(m_ShowProcesses, margin, y, check.Width(), bh);
		int sx = margin + check.Width() + gap;
		move(m_Status, sx, y, x + bw - gap - sx, bh);
		if (hdwp)
			::EndDeferWindowPos(hdwp);
		return 0;
	}

	LRESULT OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
		// a read in progress finishes (wsl.exe has a time limit); its answer finds no window and is dropped
		if (m_Reader.joinable())
			m_Reader.detach();
		bHandled = FALSE;
		return 0;
	}

	void Read() {
		if (m_Reading || !m_Props.Running)
			return;
		m_Reading = true;
		m_Status.SetWindowText((std::wstring(L"Reading the ") + T::SubjectText + L"...").c_str());
		UpdateButtons();
		if (m_Reader.joinable())
			m_Reader.join();
		m_Reader = std::jthread([hWnd = this->m_hWnd, name = m_Props.Distro.Name] {
			auto result = std::make_unique<Result>();
			result->Ok = T::Query(name, result->Nodes, result->Error);
			if (::PostMessage(hWnd, WM_READ, 0, reinterpret_cast<LPARAM>(result.get())))
				result.release();
			});
	}

	LRESULT OnRead(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/) {
		std::unique_ptr<Result> result(reinterpret_cast<Result*>(lParam));
		m_Reading = false;
		if (result->Ok) {
			Fill(std::move(result->Nodes));
			m_Status.SetWindowText(Derived().StatusText().c_str());
		}
		else {
			Fill({});
			m_Status.SetWindowText((std::wstring(L"Can't read the ") + T::SubjectText + L": " + result->Error.substr(0, result->Error.find(L'\r'))).c_str());
		}
		UpdateButtons();
		return 0;
	}

	[[nodiscard]] Row const* GetRow(HTLITEM item) const {
		if (!item)
			return nullptr;
		auto index = (size_t)m_Tree.GetItemData(item);
		return index < m_Rows.size() ? &m_Rows[index] : nullptr;
	}

	// the selected process; nullptr if it's a node or nothing is
	[[nodiscard]] Process const* GetSelectedProcess() const {
		auto row = GetRow(m_Tree.GetSelectedItem());
		return row && row->Process >= 0 ? &m_Nodes[row->Node].Processes[row->Process] : nullptr;
	}

	// the tree from m_Nodes and m_Rows, the selection and the collapsed nodes kept (by key)
	void Fill(std::vector<TNode> nodes) {
		// the selection and the collapsed nodes, by key
		std::wstring selectedKey;
		uint32_t selectedPid = 0;
		if (auto row = GetRow(m_Tree.GetSelectedItem())) {
			selectedKey = T::KeyOf(m_Nodes[row->Node]);
			if (row->Process >= 0)
				selectedPid = T::PidOf(m_Nodes[row->Node].Processes[row->Process]);
		}
		std::unordered_set<std::wstring> collapsed;
		auto collect = [&](auto&& self, HTLITEM parent) -> void {
			for (auto item = m_Tree.GetChildItem(parent); item; item = m_Tree.GetNextSiblingItem(item))
				if (m_Tree.GetChildItem(item)) {
					if (!m_Tree.IsExpanded(item))
						collapsed.insert(T::KeyOf(m_Nodes[GetRow(item)->Node]));
					self(self, item);
				}
		};
		collect(collect, TLV_ROOT);

		bool processes = m_ShowProcesses.GetCheck() == BST_CHECKED;
		m_Tree.BeginUpdate();
		m_Tree.DeleteAllItems();
		m_Nodes = std::move(nodes);
		m_Rows.clear();
		std::vector<HTLITEM> items(m_Nodes.size());
		HTLITEM selected = nullptr;
		for (size_t i = 0; i < m_Nodes.size(); i++) {
			auto& n = m_Nodes[i];
			auto key = T::KeyOf(n);
			// a parent comes before its children
			items[i] = m_Tree.InsertItem(n.Parent < 0 ? TLV_ROOT : items[n.Parent], TLV_LAST, LPSTR_TEXTCALLBACK, 0, (LPARAM)m_Rows.size());
			m_Rows.push_back({ i });
			// also when its process is hidden or gone
			if (key == selectedKey)
				selected = items[i];
			for (int p = 0; processes && p < (int)n.Processes.size(); p++) {
				auto item = m_Tree.InsertItem(items[i], TLV_LAST, LPSTR_TEXTCALLBACK, 1, (LPARAM)m_Rows.size());
				m_Rows.push_back({ i, p });
				if (key == selectedKey && T::PidOf(n.Processes[p]) == selectedPid)
					selected = item;
			}
		}
		Sort();
		for (size_t i = 0; i < m_Nodes.size(); i++)
			if (collapsed.contains(T::KeyOf(m_Nodes[i])))
				m_Tree.Expand(items[i], false);
		m_Tree.EndUpdate();
		if (selected)
			m_Tree.SelectItem(selected, false);
	}

	void Sort() {
		m_Tree.SortChildren(TLV_ROOT, CompareItems, reinterpret_cast<LPARAM>(this), true);
	}

	static int CALLBACK CompareItems(HTLITEM h1, HTLITEM h2, LPARAM lParam) {
		auto page = reinterpret_cast<CWslTreePage*>(lParam);
		auto& r1 = *page->GetRow(h1);
		auto& r2 = *page->GetRow(h2);
		// a node's own processes before its nodes, whichever the direction
		bool p1 = r1.Process >= 0, p2 = r2.Process >= 0;
		if (p1 != p2)
			return p1 ? -1 : 1;
		auto& n1 = page->m_Nodes[r1.Node];
		auto& n2 = page->m_Nodes[r2.Node];
		int result = 0;
		if (p1) {
			auto& x = n1.Processes[r1.Process];
			auto& y = n2.Processes[r2.Process];
			result = page->Derived().CompareProcesses(x, y, page->m_SortColumn);
			if (result == 0)
				result = Compare(T::PidOf(x), T::PidOf(y));
		}
		else {
			result = page->Derived().CompareNodes(n1, n2, page->m_SortColumn);
			if (result == 0)
				result = ::_wcsicmp(T::KeyOf(n1).c_str(), T::KeyOf(n2).c_str());
		}
		return page->m_SortAscending ? result : -result;
	}

	std::wstring GetText(Row const& row, int column) const {
		auto& n = m_Nodes[row.Node];
		return row.Process >= 0 ? Derived().GetProcessText(n.Processes[row.Process], column) : Derived().GetNodeText(n, column);
	}

	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
		auto di = reinterpret_cast<NMTLVDISPINFO*>(hdr);
		if (auto row = GetRow(di->hItem); row && di->iSubItem < (int)T::Columns().size())
			wcsncpy_s(di->pszText, di->cchTextMax, GetText(*row, di->iSubItem).c_str(), _TRUNCATE);
		return 0;
	}

	LRESULT OnCustomDraw(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
		// the buttons' too
		if (hdr->hwndFrom != m_Tree) {
			bHandled = FALSE;
			return 0;
		}
		auto cd = reinterpret_cast<NMTLVCUSTOMDRAW*>(hdr);
		if (cd->nmcd.dwDrawStage == CDDS_PREPAINT)
			return CDRF_NOTIFYITEMDRAW;
		if ((cd->nmcd.dwDrawStage & CDDS_ITEMPREPAINT) == CDDS_ITEMPREPAINT && cd->hItem)
			if (auto row = GetRow(cd->hItem); row && row->Process < 0 && T::IsMuted(m_Nodes[row->Node])) {
				cd->clrText = RGB(128, 128, 128);
				return CDRF_NEWFONT;
			}
		return CDRF_DODEFAULT;
	}

	LRESULT OnSort(int /*idCtrl*/, LPNMHDR hdr, BOOL& /*bHandled*/) {
		auto ns = reinterpret_cast<NMTLVSORT*>(hdr);
		m_SortColumn = ns->iSubItem;
		m_SortAscending = ns->iDirection > 0;
		auto selected = m_Tree.GetSelectedItem();
		Sort();
		// follow the selection to its new place
		if (selected)
			m_Tree.SelectItem(selected);
		return 0;
	}

	LRESULT OnSelChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
		UpdateButtons();
		return 0;
	}

	LRESULT OnActivate(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/) {
		GoToProcess();
		return 0;
	}

	void UpdateButtons() {
		m_GoTo.EnableWindow(GetSelectedProcess() && ::IsWindow(m_Props.View));
		m_Refresh.EnableWindow(m_Props.Running && !m_Reading);
		m_ShowProcesses.EnableWindow(m_Props.Running);
	}

	void GoToProcess() {
		auto process = GetSelectedProcess();
		if (!process || !::IsWindow(m_Props.View))
			return;
		auto distro = std::make_unique<std::wstring>(m_Props.Distro.Name);
		if (::PostMessage(m_Props.View, WM_WSL_GOTO_PROCESS, T::PidOf(*process), reinterpret_cast<LPARAM>(distro.get())))
			distro.release();
	}

	LRESULT OnRightClick(int /*idCtrl*/, LPNMHDR hdr, BOOL& bHandled) {
		if (hdr->hwndFrom != m_Tree) {
			bHandled = FALSE;
			return 0;
		}
		auto ia = reinterpret_cast<NMITEMACTIVATE*>(hdr);
		if (ia->iItem < 0)
			return 0;
		CPoint pt(ia->ptAction);
		m_Tree.GetListCtrl().ClientToScreen(&pt);
		ShowMenu(pt);
		return 0;
	}

	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& bHandled) {
		// from the keyboard (-1, -1); a mouse click has its menu from NM_RCLICK
		auto item = m_Tree.GetSelectedItem();
		if (GET_X_LPARAM(lParam) != -1 || GET_Y_LPARAM(lParam) != -1 || !item || !m_Tree.IsChild(::GetFocus())) {
			bHandled = FALSE;
			return 0;
		}
		CRect rc;
		m_Tree.GetItemRect(item, &rc);
		CPoint pt(rc.left + 40, rc.bottom);
		m_Tree.GetListCtrl().ClientToScreen(&pt);
		ShowMenu(pt);
		return 0;
	}

	void ShowMenu(POINT pt) {
		auto row = GetRow(m_Tree.GetSelectedItem());
		if (!row)
			return;
		enum { GoTo = 1, Copy, CopyKey, ExpandAll, CollapseAll };
		CMenu menu;
		menu.CreatePopupMenu();
		menu.AppendMenu(MF_STRING | (m_GoTo.IsWindowEnabled() ? 0 : MF_GRAYED), GoTo, L"&Go to Process");
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, Copy, L"&Copy");
		menu.AppendMenu(MF_STRING, CopyKey, T::CopyKeyText);
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, ExpandAll, L"&Expand All");
		menu.AppendMenu(MF_STRING, CollapseAll, L"C&ollapse All");
		// a read may end while the menu is open and take the row: copied first
		std::wstring text, key = T::KeyOf(m_Nodes[row->Node]);
		for (int c = 0; c < (int)T::Columns().size(); c++)
			text += (c ? L"\t" : L"") + GetText(*row, c);
		switch (::TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, this->m_hWnd, nullptr)) {
			case GoTo: GoToProcess(); break;
			case Copy: ClipboardHelper::CopyText(this->m_hWnd, text.c_str()); break;
			case CopyKey: ClipboardHelper::CopyText(this->m_hWnd, key.c_str()); break;
			case ExpandAll: m_Tree.ExpandAll(); break;
			case CollapseAll:
				m_Tree.CollapseAll();
				// the top level stays in view
				if (auto root = m_Tree.GetChildItem(TLV_ROOT))
					m_Tree.Expand(root);
				break;
		}
	}

	LRESULT OnShowProcesses(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		// Fill reads the old nodes' keys before it takes the new ones: a copy
		Fill(std::vector<TNode>(m_Nodes));
		UpdateButtons();
		return 0;
	}

	LRESULT OnGoTo(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		GoToProcess();
		return 0;
	}

	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
		Read();
		return 0;
	}

	WslDistroProperties const& m_Props;
	std::vector<Row> m_Rows;	// the items' data are indices here
	int m_SortColumn{ 0 };
	bool m_SortAscending{ true };
	bool m_Read{ false }, m_Reading{ false };
	std::jthread m_Reader;
	CImageListManaged m_Images;
	CTreeListViewCtrl m_Tree;
	CStatic m_Status;
	CButton m_ShowProcesses, m_GoTo, m_Refresh;
};
