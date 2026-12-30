#pragma once

#include <WinSys/Com.h>

//
// What weakens a registered app ID, for the COM Registration and DCOM dialogs: red for no authentication (level None),
// orange for a launch permission granting remote launch or activation to anyone who can log on or an access permission
// granting remote access to Anonymous, yellow for a stored account (Run As a user: its password is in the LSA secrets)
// or a per-user app ID.
//
struct ComAppIdConcern {
	enum class Level { None, Note, Warning, Danger };	// yellow, orange, red

	Level Worst{ Level::None };
	std::wstring Text;	// the reasons, joined with "; "

	static ComAppIdConcern Assess(WinSys::ComAppIdRegistration const& a);
	// a Run As value that's a stored account: not the interactive user, the launching user or a service account
	static bool IsStoredAccount(std::wstring const& runAs);
};
