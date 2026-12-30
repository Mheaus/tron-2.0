// ----------------------------------------------------------------------- //
//
// MODULE  : TronClientTeams.cpp
//
// PURPOSE : Client team records of message 122, and the Derez and Team Derez messages
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronClientTeams.h"
#include "TronPlayerSkin.h"
#include "RetailStrings.h"
#include "InterfaceMgr.h"
#include "GameClientShell.h"
#include "ClientInfoMgr.h"
#include "ClientUtilities.h"
#include "HUDMgr.h"
#include "ClientSoundMgr.h"
#include "MultiplayerMovement.h"
#include "PlayerMgr.h"
#include "SubroutineMgr.h"

namespace
{
	enum
	{
		kSubSettings = 0x32,
		kSubRoundEnd = 0x33,
		kSubCountdown = 0x34,
		kSubGameStart = 0x35,
		kSubTimeWarning = 0x36,
		kSubFrozen = 0x38,
		kSubTeamTable = 0x50,
		kSubTeamChange = 0x51,
		kSubPingTooHigh = 0x53,
		kSubMapChange = 0x65,
	};

	// Retail 0x100f1410: CRES 3350 + team id for the ids below 8, else 3358.
	enum
	{
		kStrPingTooHigh = 335,
		kStrNextLevel = 571,
		kStrFirstTeamName = 3350,
		kStrOtherTeam = 3358,
		kStrNoWinner = 3380,
		kStrGameCountdown = 3462,
		kStrGameWinner = 3484,
		kStrGameTie = 3485,
	};
}

CTronClientTeams& CTronClientTeams::Instance()
{
	static CTronClientTeams s_Instance;
	return s_Instance;
}

CTronClientTeams::CTronClientTeams()
{
	m_bBoardHeld = false;
	m_nRoundsPlayed = 0;
	memset(m_aRoundsWon, 0, sizeof(m_aRoundsWon));
	Clear();
}

void CTronClientTeams::Clear()
{
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
	{
		m_aTeams[i] = TronTeamRecord();
		m_aTeams[i].nId = (uint8)i;
	}
	m_nNumTeams = 0;
	m_nMaxTeamSize = 0;
	m_nTeamA = 0;
	m_nTeamB = 1;
	m_sNameA.clear();
	m_sNameB.clear();
	m_mapCycleRecords.clear();
	m_nRevision++;
}

// Retail 0x100bea53: one bit, 0 for a team update (0x100f12b0), 1 for a player update. The derezzes of the player also
// come with MID_PLAYER_SCORE, where the client reads them.
void CTronClientTeams::OnTeamUpdate(ILTMessage_Read* pMsg)
{
	if (pMsg->Readbool())
	{
		if (g_pGameClientShell->GetGameType() == eGameTypeMultiplayerLightcycles)
		{
			TronCycleRecord cycle;
			cycle.Read(pMsg);
			m_mapCycleRecords[cycle.nClientId] = cycle;
			m_nRevision++;
			return;
		}
		TronPlayerRecord player;
		player.Read(pMsg);
		CLIENT_INFO* pInfo = g_pInterfaceMgr->GetClientInfoMgr()->GetClientByID(player.nClientId);
		if (!pInfo)
		{
			g_pLTClient->CPrint("ClientTeams: message 122 for player %u, who is not in the client list.", player.nClientId);
			return;
		}
		pInfo->nGameWins = player.nGameWins;
		pInfo->nGameState = player.nState;
		m_nRevision++;
		return;
	}
	const uint8 nId = (uint8)pMsg->PeekBits(8);
	if (nId >= TronTeamRecord::kNumTeams)
	{
		g_pLTClient->CPrint("ClientTeams: message 122 for team %d, which does not exist.", nId);
		return;
	}
	m_aTeams[nId].Read(pMsg);
	m_nRevision++;
	UpdateTronHandSkins();
}

TronCycleRecord CTronClientTeams::GetCycleRecord(uint32 nClientId) const
{
	std::map<uint32, TronCycleRecord>::const_iterator it = m_mapCycleRecords.find(nClientId);
	return it == m_mapCycleRecords.end() ? TronCycleRecord() : it->second;
}

int CTronClientTeams::GetTeamOfClient(uint32 nClientId) const
{
	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		const std::vector<uint32>& lst = m_aTeams[t].lstMembers;
		for (size_t i = 0; i < lst.size(); i++)
			if (lst[i] == nClientId)
				return t;
	}
	return TronTeamRecord::kSpectatorTeam;
}

std::string CTronClientTeams::GetTeamName(int nTeam) const
{
	char szName[128];
	const int nId = (nTeam >= 0 && nTeam < 8) ? kStrFirstTeamName + nTeam : kStrOtherTeam;
	if (!LoadRetailString(nId, szName, sizeof(szName)))
	{
		g_pLTClient->CPrint("ClientTeams: retail string %d is missing.", nId);
		LTSNPrintF(szName, sizeof(szName), "%d", nTeam);
	}
	return szName;
}

std::string CTronClientTeams::GetTeamName(int nTeam, int nMaxTeamSize, const std::map<uint32, int>& mapTeams) const
{
	if (nMaxTeamSize > 1)
		return GetTeamName(nTeam);
	for (std::map<uint32, int>::const_iterator it = mapTeams.begin(); it != mapTeams.end(); ++it)
	{
		if (it->second != nTeam)
			continue;
		if (const char* szPlayer = g_pInterfaceMgr->GetClientInfoMgr()->GetPlayerName(it->first))
			return szPlayer;
	}
	// Retail has an empty name for a team without players. The port shows the number, so that the row stays visible.
	char szTeam[16];
	LTSNPrintF(szTeam, sizeof(szTeam), "%d", nTeam + 1);
	return szTeam;
}

// Retail Derez handler 0x10010280.
void CTronClientTeams::OnDerezMessage(ILTMessage_Read* pMsg)
{
	const uint8 nSub = pMsg->Readuint8();
	switch (nSub)
	{
		case kSubSettings:
			OnSettings(pMsg);
			break;

		case kSubCountdown:
			OnCountdown(pMsg);
			break;

		// Retail reads this message and does nothing (0x100c1510).
		case kSubTimeWarning:
			break;

		// Retail 0x10011250.
		case kSubFrozen:
			g_pPlayerMgr->SetFrozen(pMsg->Readbool());
			break;

		case kSubPingTooHigh:
			ShowPingRefusal(pMsg);
			break;

		// Retail 0x10011270.
		case kSubMapChange:
		{
			char szText[256] = "";
			LoadRetailString(kStrNextLevel, szText, sizeof(szText));
			ShowLine(szText);
		}
		break;

		case kSubTeamTable:
		{
			Clear();
			m_nNumTeams = pMsg->Readuint8();
			m_nMaxTeamSize = pMsg->Readuint8();
			m_nRevision++;
			if (g_pGameClientShell->GetGameType() != eGameTypeTeamDeathmatch)
				break;
			m_nTeamA = pMsg->Readuint8();
			m_nTeamB = pMsg->Readuint8();
			pMsg->Readuint8();
			char szName[64];
			pMsg->ReadString(szName, sizeof(szName));
			m_sNameA = szName;
			pMsg->ReadString(szName, sizeof(szName));
			m_sNameB = szName;
		}
		break;

		case kSubTeamChange:
		{
			const uint32 nClientId = pMsg->Readuint32();
			const uint8 nTeam = pMsg->Readuint8();
			for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
			{
				std::vector<uint32>& lst = m_aTeams[t].lstMembers;
				for (size_t i = 0; i < lst.size(); i++)
				{
					if (lst[i] == nClientId)
					{
						lst.erase(lst.begin() + i);
						break;
					}
				}
			}
			if (nTeam < TronTeamRecord::kNumTeams)
				m_aTeams[nTeam].lstMembers.push_back(nClientId);
			m_nRevision++;
		}
		break;

		case kSubRoundEnd:
			OnRoundEnd(pMsg);
			break;

		case kSubGameStart:
			OnGameStart(pMsg);
			break;

		default:
			g_pLTClient->CPrint("ClientTeams: Derez message 200 has the unknown sub 0x%x.", nSub);
			break;
	}
}

const std::string& CTronClientTeams::GetHostTeamName(int nTeam) const
{
	static const std::string s_sEmpty;
	if (nTeam == m_nTeamA)
		return m_sNameA;
	if (nTeam == m_nTeamB)
		return m_sNameB;
	return s_sEmpty;
}

// Retail 0x10011290 (Derez), 0x1000f3d1 (Disc Arena) and 0x10017e31 (light cycles): a message box.
void CTronClientTeams::ShowPingRefusal(ILTMessage_Read* pMsg)
{
	char szText[256] = "";
	const int nPing = pMsg->Readuint16();
	const int nMaxPing = pMsg->Readuint16();
	FormatRetailString(kStrPingTooHigh, szText, sizeof(szText), nPing, nMaxPing);
	g_pLTClient->CPrint("ClientTeams: %s", szText);
	MBCreate mb;
	mb.eType = LTMB_OK;
	g_pInterfaceMgr->ShowMessageBox(szText, &mb);
}

void CTronClientTeams::ShowLine(const char* szText) const
{
	g_pLTClient->CPrint("ClientTeams: %s", szText);
	if (g_pChatMsgs)
		g_pChatMsgs->AddMessage(szText);
}

// Retail 0x1000f6a0 (Disc Arena), 0x10011450 (Derez) and 0x100186b0 (light cycles).
bool CTronClientTeams::SayTeamLine(int nFirstLine, int nTeam, int nMaxTeamSize, int nSwapped)
{
	if (nMaxTeamSize <= 1 || nTeam < 0 || nTeam >= 8)
		return false;
	if (nTeam == nSwapped)
		nTeam++;
	else if (nTeam == nSwapped + 1)
		nTeam--;
	SayLine(nFirstLine + nTeam);
	return true;
}

void CTronClientTeams::SayLine(int nLine)
{
	char szFile[64];
	LTSNPrintF(szFile, sizeof(szFile), "voice\\%d.wav", nLine);
	g_pClientSoundMgr->PlayInterfaceSound(szFile);
}

// Retail 0x10010430: the air control, the derez limit and the time left. The Derez games also have their own fall
// heights (450 and 750).
void CTronClientTeams::OnSettings(ILTMessage_Read* pMsg)
{
	const uint8 nAirControl = pMsg->Readuint8();
	pMsg->Readuint8();
	pMsg->Readfloat();
	MultiplayerMovement::SetAirControl(nAirControl);
	MultiplayerMovement::SetDerezFallHeights();
}

// Retail 0x10010a40.
void CTronClientTeams::OnCountdown(ILTMessage_Read* pMsg)
{
	const int nSeconds = pMsg->Readuint16();
	if (nSeconds == 0)
		return;
	char szText[256] = "";
	FormatString(kStrGameCountdown, szText, sizeof(szText), nSeconds);
	ShowLine(szText);
	if (nSeconds <= 5)
		g_pClientSoundMgr->PlayInterfaceSound("snd\\event\\mp_countdown.WAV");
}

// Retail 0x10010920: the score board goes away. In game type 8 a client on team 16 opens the team screen (index 41).
void CTronClientTeams::OnGameStart(ILTMessage_Read* pMsg)
{
	pMsg->Readfloat();
	HoldBoard(false);
	uint32 nLocalId = 0;
	g_pLTClient->GetLocalClientID(&nLocalId);
	if (g_pGameClientShell->GetGameType() == eGameTypeTeamDeathmatch && GetTeamOfClient(nLocalId) == TronTeamRecord::kSpectatorTeam)
	{
		g_pLTClient->CPrint("ClientTeams: client %u has no team. The team screen opens.", nLocalId);
		g_pInterfaceMgr->SwitchToScreen(SCREEN_ID_TDM_TEAM_SELECT);
	}
	else
		SayLine(kLineGo);
}

void CTronClientTeams::HoldBoard(bool bHold)
{
	if (m_bBoardHeld == bHold || !g_pScores)
		return;
	m_bBoardHeld = bHold;
	g_pScores->Show(bHold);
}

// One more round for the winner of an entry of sub 0x33. Returns its name. In game type 8 the index is a team, in
// game type 4 it is a place in the member list of team 0 (0x10010e61).
std::string CTronClientTeams::AddRoundWin(int nIndex)
{
	if (g_pGameClientShell->GetGameType() == eGameTypeTeamDeathmatch)
	{
		if (nIndex >= 0 && nIndex < TronTeamRecord::kSpectatorTeam)
			m_aRoundsWon[nIndex]++;
		return GetTeamName(nIndex);
	}
	const std::vector<uint32>& lstMembers = m_aTeams[0].lstMembers;
	if (nIndex < 0 || nIndex >= (int)lstMembers.size())
	{
		g_pLTClient->CPrint("ClientTeams: the round end names player %d of %d.", nIndex, (int)lstMembers.size());
		return "";
	}
	m_mapPlayerRoundsWon[lstMembers[nIndex]]++;
	const char* szPlayer = g_pInterfaceMgr->GetClientInfoMgr()->GetPlayerName(lstMembers[nIndex]);
	return szPlayer ? szPlayer : "";
}

int CTronClientTeams::GetPlayerRoundsWon(uint32 nClientId) const
{
	std::map<uint32, int>::const_iterator it = m_mapPlayerRoundsWon.find(nClientId);
	return it == m_mapPlayerRoundsWon.end() ? 0 : it->second;
}

// Retail 0x10010ae0, 0x10010cd0 and 0x10010ed0. The entries come the best first. The entries with the score of the
// first entry share the round: each of them gets one round win. The board stays until the next game starts, the
// player is frozen and loses the subroutines.
void CTronClientTeams::OnRoundEnd(ILTMessage_Read* pMsg)
{
	m_nRoundsPlayed++;
	const int nEntries = pMsg->Readuint8();
	std::vector<std::pair<int, int> > lstEntries;
	for (int i = 0; i < nEntries; i++)
	{
		const int nScore = (int8)pMsg->Readuint8();
		const int nIndex = (int8)pMsg->Readuint8();
		lstEntries.push_back(std::make_pair(nScore, nIndex));
	}
	char szText[256] = "";
	if (lstEntries.empty())
		FormatString(kStrNoWinner, szText, sizeof(szText));
	else
	{
		int nWinners = 1;
		while (nWinners < (int)lstEntries.size() && lstEntries[nWinners].first == lstEntries[0].first)
			nWinners++;
		std::string sName;
		for (int i = 0; i < nWinners; i++)
			sName = AddRoundWin(lstEntries[i].second);
		if (nWinners > 1)
			FormatString(kStrGameTie, szText, sizeof(szText), nWinners);
		else
		{
			FormatString(kStrGameWinner, szText, sizeof(szText), sName.c_str());
			if (g_pGameClientShell->GetGameType() == eGameTypeTeamDeathmatch)
				SayTeamLine(20868, lstEntries[0].second, m_nMaxTeamSize, 6);
		}
	}
	ShowLine(szText);
	HoldBoard(true);
	g_pPlayerMgr->SetFrozen(true);
	if (g_pSubroutineMgr)
		g_pSubroutineMgr->ResetMultiplayerInventory();
	m_nRevision++;
}

void CTronClientTeams::OnExitWorld()
{
	HoldBoard(false);
	memset(m_aRoundsWon, 0, sizeof(m_aRoundsWon));
	m_mapPlayerRoundsWon.clear();
	m_nRoundsPlayed = 0;
}
