#include "pch.h"
#include "FilterQuery.h"

namespace {
	std::wstring Lower(std::wstring_view text) {
		std::wstring lower(text);
		if (!lower.empty())
			::CharLowerBuff(lower.data(), (DWORD)lower.size());
		return lower;
	}

	bool IsSpace(wchar_t ch) {
		return ch == L' ' || ch == L'\t';
	}
}

FilterQuery::FilterQuery(std::wstring_view text) {
	auto lower = Lower(text);
	size_t pos = 0, size = lower.size();
	while (pos < size) {
		while (pos < size && IsSpace(lower[pos]))
			pos++;
		if (pos == size)
			break;
		Term term;
		// a lone ! is a word of its own
		if (lower[pos] == L'!' && pos + 1 < size && !IsSpace(lower[pos + 1])) {
			term.Exclude = true;
			pos++;
		}
		// the word, its quotes left out; the first colon outside quotes, after a part that had none
		std::wstring word;
		size_t colon = std::wstring::npos;
		bool quoted = false;
		while (pos < size && !IsSpace(lower[pos])) {
			if (lower[pos] == L'"') {
				quoted = true;
				auto end = lower.find(L'"', pos + 1);
				if (end == std::wstring::npos)
					end = size;
				word += lower.substr(pos + 1, end - pos - 1);
				pos = end == size ? size : end + 1;
				continue;
			}
			if (lower[pos] == L':' && colon == std::wstring::npos && !quoted)
				colon = word.size();
			word += lower[pos++];
		}
		if (colon != std::wstring::npos && colon >= 2
			&& std::all_of(word.begin(), word.begin() + colon, [](wchar_t ch) { return ::IsCharAlphaNumeric(ch) != FALSE; })) {
			term.Field = word.substr(0, colon);
			term.Text = word.substr(colon + 1);
		}
		else {
			term.Text = word;
		}
		term.Whole = std::move(word);
		// "field:" alone, or "" : nothing to match yet
		if (term.Text.empty())
			continue;
		m_Terms.push_back(std::move(term));
	}
}

bool FilterQuery::IsEmpty() const {
	return m_Terms.empty();
}

std::vector<FilterQuery::Term> const& FilterQuery::GetTerms() const {
	return m_Terms;
}

std::wstring FilterQuery::FieldName(std::wstring_view name) {
	std::wstring result;
	for (auto ch : name)
		if (::IsCharAlphaNumeric(ch))
			result += ch;
	return Lower(result);
}

bool FilterQuery::Matches(size_t count, std::function<std::wstring_view(size_t)> const& name,
	std::function<std::wstring(size_t)> const& text) const {
	if (m_Terms.empty())
		return true;
	// each field's text, lowercase, asked once and only when a word needs it
	std::vector<std::optional<std::wstring>> texts(count);
	auto contains = [&](size_t i, std::wstring const& word) {
		if (!texts[i])
			texts[i] = Lower(text(i));
		return texts[i]->find(word) != std::wstring::npos;
	};
	std::vector<size_t> scope;
	for (auto& term : m_Terms) {
		scope.clear();
		auto word = &term.Text;
		if (!term.Field.empty()) {
			for (size_t i = 0; i < count; i++)
				if (FieldName(name(i)).starts_with(term.Field))
					scope.push_back(i);
			// no such field: the colon is part of the word (C:\Windows)
			if (scope.empty())
				word = &term.Whole;
		}
		bool found = false;
		if (scope.empty()) {
			for (size_t i = 0; i < count && !found; i++)
				found = contains(i, *word);
		}
		else {
			for (auto i : scope)
				if (found = contains(i, *word); found)
					break;
		}
		if (found == term.Exclude)
			return false;
	}
	return true;
}

bool FilterQuery::Matches(std::initializer_list<std::pair<std::wstring_view, std::wstring_view>> fields) const {
	auto first = fields.begin();
	return Matches(fields.size(), [&](size_t i) { return first[i].first; }, [&](size_t i) { return std::wstring(first[i].second); });
}
