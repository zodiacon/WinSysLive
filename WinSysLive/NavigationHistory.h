#pragma once

#include <vector>
#include <optional>

// Details > Back and Forward: the places the window was at before each Go to (a tab and what was selected in it). A Go
// to records where it came from and drops the Forward list; Back and Forward move between the two lists as a browser's
// do. Places equal to the current one are passed over. At most Max on each side.
template<typename Place>
class NavigationHistory {
public:
	static constexpr size_t Max = 50;

	// a Go to, from the place
	void Jumped(Place const& from) {
		if (m_Back.empty() || !(m_Back.back() == from))
			Add(m_Back, from);
		m_Forward.clear();
	}

	// the place to go back to, from the current one (which Forward then returns to)
	std::optional<Place> Back(Place const& current) {
		return Move(m_Back, m_Forward, current);
	}
	std::optional<Place> Forward(Place const& current) {
		return Move(m_Forward, m_Back, current);
	}

	bool CanGoBack() const {
		return !m_Back.empty();
	}
	bool CanGoForward() const {
		return !m_Forward.empty();
	}
	size_t GetBackCount() const {
		return m_Back.size();
	}

private:
	static void Add(std::vector<Place>& list, Place const& place) {
		list.push_back(place);
		if (list.size() > Max)
			list.erase(list.begin());
	}

	static std::optional<Place> Move(std::vector<Place>& from, std::vector<Place>& to, Place const& current) {
		while (!from.empty()) {
			auto place = from.back();
			from.pop_back();
			if (place == current)
				continue;
			if (to.empty() || !(to.back() == current))
				Add(to, current);
			return place;
		}
		return std::nullopt;
	}

	std::vector<Place> m_Back, m_Forward;	// the nearest last
};
