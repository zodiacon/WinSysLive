#include "pch.h"
#include "TestFramework.h"
#include "../WinSysLive/FilterQuery.h"

// The filter boxes' query (WinSysLive\FilterQuery.h): words that must all match, "phrases", !excluded words, field:word
// on the fields the view searches, and a colon that isn't a field's (C:\Windows)

namespace {
	// a process row as the Processes tab searches it
	bool MatchesProcess(std::wstring const& filter, std::wstring const& name = L"svchost.exe", std::wstring const& pid = L"1234",
		std::wstring const& user = L"NT AUTHORITY\\SYSTEM", std::wstring const& commandLine = L"C:\\Windows\\System32\\svchost.exe -k netsvcs -p") {
		return FilterQuery(filter).Matches({ { L"Name", name }, { L"PID", pid }, { L"User Name", user }, { L"Command Line", commandLine } });
	}
}

TEST(Filter_Parse) {
	CHECK(FilterQuery(L"").IsEmpty());
	CHECK(FilterQuery(L"   ").IsEmpty());
	// "field:" with nothing after it yet, and empty quotes: nothing to match
	CHECK(FilterQuery(L"user: \"\"").IsEmpty());

	FilterQuery query(L"Svc !Defender user:\"Local Service\" c:\\x \"a b\" !");
	auto& terms = query.GetTerms();
	CHECK_EQ(terms.size(), size_t(6));
	CHECK_EQ(terms[0].Text, std::wstring(L"svc"));
	CHECK(!terms[0].Exclude && terms[0].Field.empty());
	CHECK_EQ(terms[1].Text, std::wstring(L"defender"));
	CHECK(terms[1].Exclude);
	CHECK_EQ(terms[2].Field, std::wstring(L"user"));
	CHECK_EQ(terms[2].Text, std::wstring(L"local service"));
	// one letter before the colon: a drive, not a field
	CHECK(terms[3].Field.empty());
	CHECK_EQ(terms[3].Text, std::wstring(L"c:\\x"));
	CHECK_EQ(terms[4].Text, std::wstring(L"a b"));
	// a lone ! is a word
	CHECK_EQ(terms[5].Text, std::wstring(L"!"));
	CHECK(!terms[5].Exclude);

	CHECK_EQ(FilterQuery::FieldName(L"CPU (%)"), std::wstring(L"cpu"));
	CHECK_EQ(FilterQuery::FieldName(L"Command Line"), std::wstring(L"commandline"));
}

TEST(Filter_Words) {
	CHECK(MatchesProcess(L""));
	CHECK(MatchesProcess(L"SVCHOST"));
	CHECK(MatchesProcess(L"23"));
	CHECK(!MatchesProcess(L"explorer"));
	// every word, in any field
	CHECK(MatchesProcess(L"svchost netsvcs"));
	CHECK(MatchesProcess(L"system 1234"));
	CHECK(!MatchesProcess(L"svchost explorer"));
	// a phrase keeps its spaces
	CHECK(MatchesProcess(L"\"-k netsvcs\""));
	CHECK(!MatchesProcess(L"\"netsvcs -k\""));
	// a word starting with - is a word (command lines' switches), not an exclusion
	CHECK(MatchesProcess(L"-k"));
	CHECK(!MatchesProcess(L"-x"));
}

TEST(Filter_Exclude) {
	CHECK(!MatchesProcess(L"!svchost"));
	CHECK(MatchesProcess(L"!explorer"));
	CHECK(MatchesProcess(L"svchost !explorer"));
	CHECK(!MatchesProcess(L"svchost !netsvcs"));
	CHECK(!MatchesProcess(L"!\"-k netsvcs\""));
	// excluded from one field only
	CHECK(MatchesProcess(L"!name:netsvcs"));
	CHECK(!MatchesProcess(L"!command:netsvcs"));
}

TEST(Filter_Fields) {
	CHECK(MatchesProcess(L"user:system"));
	CHECK(MatchesProcess(L"USER:System"));
	// a field's name is the start of a column's, without its spaces
	CHECK(MatchesProcess(L"username:system"));
	CHECK(MatchesProcess(L"commandline:netsvcs"));
	CHECK(MatchesProcess(L"command:netsvcs"));
	// the word must be in that field, not another
	CHECK(!MatchesProcess(L"name:netsvcs"));
	CHECK(!MatchesProcess(L"pid:svchost"));
	CHECK(MatchesProcess(L"pid:234"));
	CHECK(MatchesProcess(L"user:\"authority\\system\""));
	CHECK(!MatchesProcess(L"user:\"system authority\""));
	// no such field: the colon is part of the word
	CHECK(MatchesProcess(L"c:\\windows"));
	CHECK(MatchesProcess(L"C:\\Windows\\System32"));
	CHECK(!MatchesProcess(L"d:\\windows"));
	CHECK(!MatchesProcess(L"nosuchfield:svchost"));
	CHECK(MatchesProcess(L"nosuchfield:svchost", L"nosuchfield:svchost.exe"));
}

TEST(Filter_AsksOnlyWhatItNeeds) {
	// a field's text is asked for once, and not at all when an earlier field matched
	int asked[3]{};
	std::wstring names[] = { L"Name", L"PID", L"Command Line" }, texts[] = { L"svchost.exe", L"1234", L"-k netsvcs" };
	auto matches = [&](std::wstring const& filter) {
		std::ranges::fill(asked, 0);
		return FilterQuery(filter).Matches(3, [&](size_t i) { return std::wstring_view(names[i]); },
			[&](size_t i) { asked[i]++; return texts[i]; });
	};
	CHECK(matches(L"svchost"));
	CHECK_EQ(asked[0], 1);
	CHECK_EQ(asked[1] + asked[2], 0);
	CHECK(matches(L"svchost netsvcs svc"));
	CHECK_EQ(asked[0], 1);
	CHECK_EQ(asked[1], 1);
	CHECK_EQ(asked[2], 1);
	CHECK(matches(L"pid:12"));
	CHECK_EQ(asked[0] + asked[2], 0);
	CHECK(matches(L""));
	CHECK_EQ(asked[0] + asked[1] + asked[2], 0);
}
