#pragma once

#include <vector>
#include <algorithm>
#include <optional>

// The tabs closed most recently, for Details > Reopen Closed Tab: each with the place it had among the tabs. A tab
// closed again moves to the top; the oldest go past Max.
template<typename Type>
class ClosedTabs {
public:
	struct Entry {
		Type Tab;
		int Page;	// its index among the tabs when it closed
	};
	static constexpr size_t Max = 20;

	void Push(Type tab, int page) {
		std::erase_if(m_Entries, [&](auto& e) { return e.Tab == tab; });
		m_Entries.push_back({ tab, page });
		if (m_Entries.size() > Max)
			m_Entries.erase(m_Entries.begin());
	}

	// the most recent one that isn't open again (isOpen(tab)), taken off with those above it; false if none
	template<typename IsOpen>
	bool Pop(IsOpen isOpen, Entry& entry) {
		while (!m_Entries.empty()) {
			entry = m_Entries.back();
			m_Entries.pop_back();
			if (!isOpen(entry.Tab))
				return true;
		}
		return false;
	}

	template<typename IsOpen>
	bool CanPop(IsOpen isOpen) const {
		return std::ranges::any_of(m_Entries, [&](auto& e) { return !isOpen(e.Tab); });
	}

	// where the tab was when it closed last, if it's in the list (Go Back opening it again puts it there)
	std::optional<int> FindPage(Type tab) const {
		auto it = std::ranges::find(m_Entries, tab, &Entry::Tab);
		return it == m_Entries.end() ? std::nullopt : std::optional<int>(it->Page);
	}

	size_t GetCount() const {
		return m_Entries.size();
	}

private:
	std::vector<Entry> m_Entries;	// the most recent last
};
