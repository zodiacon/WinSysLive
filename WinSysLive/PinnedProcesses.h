#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <algorithm>
#include <wctype.h>

// Process > Pin to Top: the image names (case-insensitive) whose processes the Processes view keeps at the top, saved
// in the ProcessPinned setting as "name|name" ('|' can't be in a file name)
class PinnedProcesses {
public:
	PinnedProcesses() = default;
	explicit PinnedProcesses(std::wstring_view text) {
		size_t start = 0;
		while (start <= text.size()) {
			auto end = text.find(L'|', start);
			if (end == std::wstring_view::npos)
				end = text.size();
			Add(text.substr(start, end - start));
			start = end + 1;
		}
	}

	std::wstring ToText() const {
		std::wstring text;
		for (auto& name : m_Names)
			text += (text.empty() ? L"" : L"|") + name;
		return text;
	}

	bool Contains(std::wstring_view name) const {
		return !name.empty() && std::ranges::contains(m_Names, Normalize(name));
	}

	// pins the name, or unpins it if it's pinned; whether it's pinned now
	bool Toggle(std::wstring_view name) {
		auto key = Normalize(name);
		if (key.empty())
			return false;
		if (std::erase(m_Names, key))
			return false;
		m_Names.push_back(key);
		return true;
	}

	bool IsEmpty() const {
		return m_Names.empty();
	}
	size_t GetCount() const {
		return m_Names.size();
	}

private:
	void Add(std::wstring_view name) {
		auto key = Normalize(name);
		if (!key.empty() && !std::ranges::contains(m_Names, key))
			m_Names.push_back(key);
	}

	static std::wstring Normalize(std::wstring_view name) {
		auto first = name.find_first_not_of(L" \t");
		if (first == std::wstring_view::npos)
			return {};
		name = name.substr(first, name.find_last_not_of(L" \t") - first + 1);
		std::wstring key(name);
		for (auto& c : key)
			c = (wchar_t)::towlower(c);
		return key;
	}

	std::vector<std::wstring> m_Names;	// lowercase, in the order they were pinned
};
