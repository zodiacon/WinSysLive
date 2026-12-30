#include "pch.h"
#include "ComAppIdConcern.h"

using namespace WinSys;

bool ComAppIdConcern::IsStoredAccount(std::wstring const& runAs) {
	if (runAs.empty())
		return false;
	static const PCWSTR builtIn[] = { L"Interactive User", L"nt authority\\system", L"nt authority\\localservice",
		L"nt authority\\networkservice", L"nt authority\\local service", L"nt authority\\network service", L"SYSTEM" };
	for (auto b : builtIn)
		if (::_wcsicmp(runAs.c_str(), b) == 0)
			return false;
	return true;
}

ComAppIdConcern ComAppIdConcern::Assess(ComAppIdRegistration const& a) {
	ComAppIdConcern concern;
	auto add = [&](PCWSTR text, Level level) {
		concern.Text += (concern.Text.empty() ? L"" : L"; ") + std::wstring(text);
		concern.Worst = (std::max)(concern.Worst, level);
	};
	if (a.AuthenticationLevel == 1)
		add(L"No authentication (level None)", Level::Danger);
	if (ComSecurity::GrantsBroadRemote(a.LaunchPermission, true))
		add(L"Remote launch or activation for anyone who can log on", Level::Warning);
	if (ComSecurity::GrantsBroadRemote(a.AccessPermission, false))
		add(L"Remote access for Anonymous", Level::Warning);
	if (IsStoredAccount(a.RunAs))
		add(L"Runs as a stored account", Level::Note);
	if (a.PerUser)
		add(a.OverridesMachine ? L"Per user, over the machine's" : L"Per user", Level::Note);
	return concern;
}
