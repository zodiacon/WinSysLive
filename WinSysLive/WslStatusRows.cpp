#include "pch.h"
#include "WslStatusPage.h"

// CWslStatusPage::MakeRows apart from the page, for the tests (the page's window code needs WTLHelper)

using namespace WinSys;

namespace {
	std::wstring Join(std::vector<std::wstring> const& names) {
		std::wstring text;
		for (auto& n : names)
			text += (text.empty() ? L"" : L", ") + n;
		return text;
	}

	// "0000003fffffffff": the count and the names
	std::wstring CapabilitiesText(std::wstring const& value) {
		auto mask = WslProtocol::ParseMask(value);
		if (!mask)
			return value;
		if (*mask == 0)
			return L"None";
		auto names = WslProtocol::CapabilityNames(*mask);
		// every one the table knows
		if (*mask == 0x1ffffffffffull)
			return std::format(L"All ({})", names.size());
		return std::format(L"{}: {}", names.size(), Join(names));
	}

	std::wstring SignalsText(std::wstring const& value) {
		auto mask = WslProtocol::ParseMask(value);
		if (!mask)
			return value;
		if (*mask == 0)
			return L"None";
		// three or more real-time signals in a row as a range ("RTMIN+0 to RTMIN+30")
		auto names = WslProtocol::SignalNames(*mask);
		auto rt = [&](size_t i) { return names[i].starts_with(L"RTMIN+") ? ::_wtoi(names[i].c_str() + 6) : -1; };
		std::vector<std::wstring> shown;
		for (size_t i = 0; i < names.size(); i++) {
			size_t end = i;
			if (rt(i) >= 0)
				while (end + 1 < names.size() && rt(end + 1) == rt(end) + 1)
					end++;
			if (end - i >= 2) {
				shown.push_back(names[i] + L" to " + names[end]);
				i = end;
			}
			else
				shown.push_back(names[i]);
		}
		return Join(shown);
	}

	std::vector<std::wstring> Fields(std::wstring const& value) {
		std::vector<std::wstring> fields;
		std::wstring field;
		for (auto ch : value + L" ") {
			if (ch == L'\t' || ch == L' ') {
				if (!field.empty())
					fields.push_back(std::move(field));
				field.clear();
			}
			else
				field += ch;
		}
		return fields;
	}

	// "1000\t1000\t1000\t1000": real, effective, saved and file system
	std::wstring IdsText(std::wstring const& value, std::unordered_map<uint32_t, std::wstring> const* users) {
		auto ids = Fields(value);
		static PCWSTR const kinds[] = { L"real", L"effective", L"saved", L"file system" };
		auto name = [&](std::wstring const& id) {
			if (users)
				if (auto it = users->find((uint32_t)::wcstoul(id.c_str(), nullptr, 10)); it != users->end())
					return std::format(L"{} ({})", it->second, id);
			return id;
		};
		// all four the same: once
		if (ids.size() == 4 && std::ranges::all_of(ids, [&](auto& id) { return id == ids[0]; }))
			return name(ids[0]);
		std::wstring text;
		for (size_t i = 0; i < ids.size(); i++)
			text += std::format(L"{}{}: {}", text.empty() ? L"" : L", ", i < _countof(kinds) ? kinds[i] : L"?", name(ids[i]));
		return text;
	}
}

std::vector<SectionRow> CWslStatusPage::MakeRows(WslDetails const& details, std::unordered_map<uint32_t, std::wstring> const* users) {
	std::vector<SectionRow> rows;
	auto header = [&](PCWSTR name) { rows.push_back({ name, L"", true }); };
	auto get = [&](PCWSTR field) { return details.GetStatus(field); };
	// a row for a field the kernel has (older kernels lack some)
	auto add = [&](PCWSTR name, PCWSTR field, auto format) {
		auto it = std::ranges::find(details.Status, std::wstring_view(field), [](auto& f) -> std::wstring const& { return f.first; });
		if (it != details.Status.end())
			rows.push_back({ name, format(it->second) });
	};
	auto same = [](std::wstring const& v) { return v; };

	header(L"Credentials");
	add(L"User", L"Uid", [&](auto& v) { return IdsText(v, users); });
	add(L"Group", L"Gid", [&](auto& v) { return IdsText(v, nullptr); });
	add(L"Supplementary groups", L"Groups", [](auto& v) { return v.empty() ? std::wstring(L"None") : v; });
	add(L"Umask", L"Umask", same);

	header(L"Capabilities");
	add(L"Effective", L"CapEff", CapabilitiesText);
	add(L"Permitted", L"CapPrm", CapabilitiesText);
	add(L"Inheritable", L"CapInh", CapabilitiesText);
	add(L"Bounding", L"CapBnd", CapabilitiesText);
	add(L"Ambient", L"CapAmb", CapabilitiesText);

	header(L"Restrictions");
	add(L"No new privileges", L"NoNewPrivs", [](auto& v) { return std::wstring(v == L"1" ? L"Yes" : L"No"); });
	add(L"Seccomp", L"Seccomp", [](auto& v) {
		return std::wstring(v == L"0" ? L"Disabled" : v == L"1" ? L"Strict" : v == L"2" ? L"Filter" : v.c_str());
		});
	add(L"Seccomp filters", L"Seccomp_filters", same);
	add(L"Speculative store bypass", L"Speculation_Store_Bypass", same);
	add(L"Indirect branch speculation", L"SpeculationIndirectBranch", same);

	header(L"Signals");
	add(L"Queued", L"SigQ", [](auto& v) {
		auto slash = v.find(L'/');
		return slash == std::wstring::npos ? v : std::format(L"{} of {}", v.substr(0, slash), v.substr(slash + 1));
		});
	add(L"Pending (thread)", L"SigPnd", SignalsText);
	add(L"Pending (process)", L"ShdPnd", SignalsText);
	add(L"Blocked", L"SigBlk", SignalsText);
	add(L"Ignored", L"SigIgn", SignalsText);
	add(L"Caught", L"SigCgt", SignalsText);

	header(L"Scheduling");
	add(L"Processors allowed", L"Cpus_allowed_list", same);
	add(L"Memory nodes allowed", L"Mems_allowed_list", same);
	add(L"Voluntary context switches", L"voluntary_ctxt_switches", same);
	add(L"Involuntary context switches", L"nonvoluntary_ctxt_switches", same);

	header(L"Namespaces");
	add(L"Thread group IDs", L"NStgid", same);
	add(L"Process IDs", L"NSpid", same);
	add(L"Process group IDs", L"NSpgid", same);
	add(L"Session IDs", L"NSsid", same);

	header(L"All Fields");
	for (auto& [name, value] : details.Status) {
		auto text = value;
		std::ranges::replace(text, L'\t', L' ');
		rows.push_back({ name, std::move(text) });
	}
	return rows;
}
