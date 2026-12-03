#pragma once

#include <functional>

//
// A filter box's text as a query (CFilterBox::GetQuery): words separated by spaces, every one of which a row must match,
// in any of the fields the view searches (the columns the filter matches), ignoring case:
//   word        a field contains it
//   "a phrase"  a field contains it, spaces and all (a word in quotes may also hold a ! or a colon)
//   !word       no field contains it
//   field:word  that field contains it: field starts a column's name, its spaces and punctuation left out (pid, user,
//               command, commandline); when no field the view searches has such a name, the whole word is plain text,
//               so C:\Windows and http://... stay words. A field takes two letters at least
// Kept apart from the UI, so the tests can call it.
//
class FilterQuery {
public:
	FilterQuery() = default;
	explicit FilterQuery(std::wstring_view text);

	bool IsEmpty() const;

	// a row with count fields: name(i) is field i's name (its column's header), text(i) its text, asked only when a word
	// needs it
	bool Matches(size_t count, std::function<std::wstring_view(size_t)> const& name, std::function<std::wstring(size_t)> const& text) const;
	// fields with their names and texts at hand
	bool Matches(std::initializer_list<std::pair<std::wstring_view, std::wstring_view>> fields) const;
	// fields by a view's keys (its Column values): name(key) and text(key)
	template<typename Key, typename Name, typename Text>
	bool Matches(std::initializer_list<Key> keys, Name&& name, Text&& text) const {
		auto first = keys.begin();
		return Matches(keys.size(), [&](size_t i) { return std::wstring_view(name(first[i])); },
			[&](size_t i) { return std::wstring(text(first[i])); });
	}

	struct Term {
		std::wstring Field;	// lowercase letters and digits; empty: any field
		std::wstring Text;	// lowercase
		std::wstring Whole;	// field:text as typed (lowercase), for when no field has the name
		bool Exclude{ false };
	};
	std::vector<Term> const& GetTerms() const;

	// lowercase, letters and digits only: "Command Line" -> "commandline"
	static std::wstring FieldName(std::wstring_view name);

private:
	std::vector<Term> m_Terms;
};
