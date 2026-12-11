#include "Stdafx.h"
#include "TestBot.h"
#include <strings.h>

// The rules for the boss fights of the last missions (m10-01: the Seeker, 3400 health on Normal).

int CTestBot::DefendWeaponByName(const std::string& sName) const
{
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i)) continue;
		const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(i);
		if (pWeapon && pWeapon->szName && strcasecmp(pWeapon->szName, sName.c_str()) == 0) return i;
	}
	return -1;
}

