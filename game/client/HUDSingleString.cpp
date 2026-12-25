// ----------------------------------------------------------------------- //
//
// MODULE  : HUDSingleString.cpp
//
// PURPOSE : The status line of the multiplayer team games (retail CHUDSingleString)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDSingleString.h"
#include "HUDMgr.h"
#include "InterfaceMgr.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include "RetailStrings.h"
#include "DiscArenaClient.h"
#include "LightCycleMPClient.h"
#include "TronClientTeams.h"
#include "ClientUtilities.h"

namespace
{
	const char* const kLayoutTag = "SingleString";

	// The strings of retail 0x100a6720.
	enum
	{
		kStrNone = 0,
		kStrWaitTournament = 3463,
		kStrWaitGame = 3464,
		kStrWaitMatch = 3465,
		kStrWaitPoint = 3466,
		kStrPressF1 = 3467,
		kStrEliminated = 3483,
	};

	const int kSpectatorTeam = 16;

	GameType CurrentGameType()
	{
		return g_pGameClientShell ? g_pGameClientShell->GetGameType() : eGameTypeSingle;
	}

	bool IsDiscArena(GameType eType) { return eType == eGameTypeDiscArena || eType == eGameTypeDiscTournament; }
}

CHUDSingleString::CHUDSingleString()
{
	m_UpdateFlags = kHUDFrame;
	m_eLevel = kHUDRenderText;
	m_nStringId = kStrNone;
	m_bDiscPosition = false;
	m_fScale = 0.0f;
	m_bInited = false;
}

LTBOOL CHUDSingleString::Init()
{
	UpdateLayout();
	return LTTRUE;
}

void CHUDSingleString::Term()
{
	if (m_bInited)
		m_Text.Destroy();
	m_bInited = false;
}

void CHUDSingleString::UpdateLayout()
{
	const uint8 nFontSize = (uint8)g_pLayoutMgr->GetInt(kLayoutTag, "FontSize");
	CUIFont* pFont = g_pInterfaceResMgr->GetFont((uint8)g_pLayoutMgr->GetInt(kLayoutTag, "Font"));
	LTVector vColor = g_pLayoutMgr->GetVector(kLayoutTag, "FontColor");
	const uint32 nColor = SET_ARGB(0xFF, (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	if (!m_bInited)
	{
		m_Text.Create(" ", 0, 0, pFont, nFontSize, LTNULL);
		m_bInited = true;
	}
	m_Text.SetFont(pFont, nFontSize);
	m_Text.SetColors(nColor, nColor, nColor);
	m_fScale = 0.0f;
}

// Retail 0x100a6720, with the state that message 122 gives for the local player.
int CHUDSingleString::ChooseString() const
{
	const GameType eType = CurrentGameType();
	if (!g_pLTClient || !g_pPlayerMgr)
		return kStrNone;
	uint32 nClientId = 0;
	g_pLTClient->GetLocalClientID(&nClientId);

	// Retail 0x100a672c..0x100a6779: light cycles show only the team key line, for a spectator.
	if (eType == eGameTypeMultiplayerLightcycles)
		return CLightCycleMPClient::Instance().GetTeamOfClient(nClientId) == kSpectatorTeam ? kStrPressF1 : kStrNone;
	const CLIENT_INFO* pInfo = g_pInterfaceMgr->GetClientInfoMgr()->GetClientByID(nClientId, false);
	if (!pInfo)
		return kStrNone;
	CTronClientTeams& teams = CTronClientTeams::Instance();
	if (IsDerezGame())
	{
		if (pInfo->nGameState != TronPlayerRecord::kOut)
			return kStrNone;
		return (eType == eGameTypeTeamDeathmatch && teams.GetTeamOfClient(nClientId) == kSpectatorTeam) ? kStrPressF1 : kStrWaitGame;
	}
	if (!IsDiscArena(eType))
		return kStrNone;

	const int nTeam = CDiscArenaClient::Instance().GetLocalTeam();
	switch (pInfo->nGameState)
	{
		case TronPlayerRecord::kWaitMatch: return kStrWaitMatch;
		case TronPlayerRecord::kInMatch: return kStrWaitPoint;
		case TronPlayerRecord::kOut:
			if (nTeam == CDiscArenaClient::kNoTeam)
				return kStrPressF1;
			if (eType != eGameTypeDiscTournament)
				return kStrWaitGame;
			return teams.GetTeam(nTeam).nState == 2 ? kStrEliminated : kStrWaitTournament;
		default: return kStrNone;
	}
}

void CHUDSingleString::PlaceText()
{
	// Retail UpdateLayout 0x1003cc7c: DiscMPPosition in game types 5 and 6, else Position. The point is the centre.
	LTIntPt pos = g_pLayoutMgr->GetPoint(kLayoutTag, m_bDiscPosition ? "DiscMPPosition" : "Position");
	m_Text.SetScale(1.0f);
	pos.x -= m_Text.GetBaseWidth() / 2;
	m_Text.SetBasePos(pos);
	m_Text.ApplyPosition(m_fScale, g_pInterfaceResMgr->Get4x3Offset());
}

void CHUDSingleString::Update()
{
	if (!m_bInited)
		return;
	const int nId = ChooseString();
	const bool bDisc = IsDiscArena(CurrentGameType());
	const float fScale = g_pInterfaceResMgr->GetYRatio();
	if (nId == m_nStringId && bDisc == m_bDiscPosition && fScale == m_fScale)
		return;
	m_nStringId = nId;
	m_bDiscPosition = bDisc;
	m_fScale = fScale;
	m_sText = nId ? RetailString(nId) : std::string();
	if (nId)
	{
		m_Text.SetString(m_sText.c_str());
		PlaceText();
	}
}

void CHUDSingleString::Render()
{
	if (!m_bInited || !m_bVisible || !m_nStringId)
		return;
	m_Text.Render();
}
