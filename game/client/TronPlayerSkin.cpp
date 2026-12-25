#include "Stdafx.h"
#include "TronPlayerSkin.h"
#include "ClientWeaponBase.h"
#include "ClientWeaponMgr.h"
#include "DiscArenaClient.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include "ProfileMgr.h"
#include "TronClientTeams.h"
#include "WeaponMgr.h"

namespace
{
	const int kNumColors = 8;
	// Retail tables 0x10226bc8, 0x101eed24 and 0x101eed44.
	const char* const s_aColors[kNumColors] = { "", "_red", "_green", "_orange", "_purple", "_white", "_cyan", "_yellow" };
	const uint8 kLastDiscWeapon = 3;

	int s_nShownColor = -1;

	// Returns -1 if the game mode has no player colour. The team rule is the one of the server.
	int GetLocalColor()
	{
		const GameType eType = g_pGameClientShell->GetGameType();
		const bool bArena = eType == eGameTypeDiscArena || eType == eGameTypeDiscTournament;
		if (!IsMultiplayerGame() || (!bArena && !IsDerezGame()))
			return -1;

		CUserProfile* pProfile = g_pProfileMgr->GetCurrentProfile();
		int nColor = pProfile ? pProfile->m_nPlayerColor : 0;
		uint32 nClientId = 0;
		g_pLTClient->GetLocalClientID(&nClientId);
		if (bArena && CDiscArenaClient::Instance().GetMaxTeamSize() > 1)
		{
			const int nTeam = CDiscArenaClient::Instance().GetTeamOfClient(nClientId);
			if (nTeam < CDiscArenaClient::kNoTeam)
				nColor = nTeam;
		}
		else if (eType == eGameTypeTeamDeathmatch)
		{
			const int nTeam = CTronClientTeams::Instance().GetTeamOfClient(nClientId);
			if (nTeam < TronTeamRecord::kSpectatorTeam)
				nColor = nTeam;
		}
		return nColor < kNumColors ? nColor : -1;
	}

	void SetSkin(ObjectCreateStruct& ocs, int nSkin, const char* szBase, int nColor)
	{
		snprintf(ocs.m_SkinNames[nSkin], MAX_CS_FILENAME_LEN, "%s%s.dtx", szBase, s_aColors[nColor]);
	}
}

void SetTronHandSkins(const WEAPON* pWeapon, ObjectCreateStruct& ocs)
{
	const int nColor = GetLocalColor();
	s_nShownColor = nColor;
	if (nColor < 0)
		return;
	SetSkin(ocs, 0, "Weapons\\Hands\\skins_pv\\PV_HandsLeft", nColor);
	SetSkin(ocs, 1, "Weapons\\Hands\\skins_pv\\PV_Hands", nColor);
	if (!IsDerezGame() || (pWeapon->nId > 0 && pWeapon->nId <= kLastDiscWeapon))
		SetSkin(ocs, 2, "Weapons\\Disc\\skins_pv\\PV_Disc", nColor);
}

void UpdateTronHandSkins()
{
	if (GetLocalColor() == s_nShownColor || !g_pPlayerMgr || !g_pPlayerMgr->GetClientWeaponMgr())
		return;
	IClientWeaponBase* pWeapon = g_pPlayerMgr->GetClientWeaponMgr()->GetCurrentClientWeapon();
	if (pWeapon)
		pWeapon->ResetWeaponFilenames();
}
