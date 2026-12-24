// ----------------------------------------------------------------------- //
//
// MODULE  : TronClientTeams.cpp
//
// PURPOSE : Client team records of message 122, and the Team Derez team table
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronClientTeams.h"
#include "RetailStrings.h"
#include "InterfaceMgr.h"
#include "GameClientShell.h"
#include "ClientInfoMgr.h"
#include "ClientUtilities.h"
#include "HUDMgr.h"

namespace
{
	enum
	{
		kSubRoundEnd = 0x33,
		kSubGameStart = 0x35,
		kSubTeamTable = 0x50,
		kSubTeamChange = 0x51,
	};

	// Retail 0x100f1410: CRES 3350 + team id for the ids below 8, else 3358.
	enum
	{
		kStrFirstTeamName = 3350,
		kStrOtherTeam = 3358,
		kStrNoWinner = 3380,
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
	Clear();
	ResetRoundWins();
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
	m_nRevision++;
}

// Retail 0x100be8e0: one bit, 0 for a team update (0x100f12b0). Bit 1 is a player stats update.
void CTronClientTeams::OnTeamUpdate(ILTMessage_Read* pMsg)
{
	if (pMsg->Readbool())
	{
		static bool s_bLogged = false;
		if (!s_bLogged)
			g_pLTClient->CPrint("ClientTeams: message 122 with a player stats update. The port does not read it.");
		s_bLogged = true;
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

// Retail Derez handler 0x10010280, the subs of the team game: 0x50 (0x100106d0), 0x51 (0x10010ff0) and 0x35
// (0x10010920). The other subs are not ported.
void CTronClientTeams::OnDerezMessage(ILTMessage_Read* pMsg)
{
	const uint8 nSub = pMsg->Readuint8();
	switch (nSub)
	{
		case kSubTeamTable:
		{
			Clear();
			m_nNumTeams = pMsg->Readuint8();
			m_nMaxTeamSize = pMsg->Readuint8();
			m_nTeamA = pMsg->Readuint8();
			m_nTeamB = pMsg->Readuint8();
			pMsg->Readuint8();
			char szName[64];
			pMsg->ReadString(szName, sizeof(szName));
			m_sNameA = szName;
			pMsg->ReadString(szName, sizeof(szName));
			m_sNameB = szName;
			m_nRevision++;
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

		// Retail 0x10010980: in game type 8 a client on team 16 opens the team screen (index 41).
		case kSubGameStart:
		{
			pMsg->Readfloat();
			uint32 nLocalId = 0;
			g_pLTClient->GetLocalClientID(&nLocalId);
			if (g_pGameClientShell->GetGameType() == eGameTypeTeamDeathmatch && GetTeamOfClient(nLocalId) == TronTeamRecord::kSpectatorTeam)
			{
				g_pLTClient->CPrint("ClientTeams: client %u has no team. The team screen opens.", nLocalId);
				g_pInterfaceMgr->SwitchToScreen(SCREEN_ID_TDM_TEAM_SELECT);
			}
		}
		break;

		default:
			g_pLTClient->CPrint("ClientTeams: Derez message 200 sub 0x%x is not ported.", nSub);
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

// Retail 0x10010ae0, 0x10010cd0 and 0x10010ed0 (game type 8). The entries come the best first. The teams with the
// score of the first entry share the round: each of them gets one round win.
void CTronClientTeams::OnRoundEnd(ILTMessage_Read* pMsg)
{
	m_nRoundsPlayed++;
	const int nEntries = pMsg->Readuint8();
	std::vector<std::pair<int, int> > lstEntries;
	for (int i = 0; i < nEntries; i++)
	{
		const int nScore = (int8)pMsg->Readuint8();
		const int nTeam = (int8)pMsg->Readuint8();
		lstEntries.push_back(std::make_pair(nScore, nTeam));
	}
	char szText[256] = "";
	if (lstEntries.empty())
		FormatString(kStrNoWinner, szText, sizeof(szText));
	else
	{
		int nWinners = 1;
		while (nWinners < (int)lstEntries.size() && lstEntries[nWinners].first == lstEntries[0].first)
			nWinners++;
		if (nWinners > 1)
			FormatString(kStrGameTie, szText, sizeof(szText), nWinners);
		else
			FormatString(kStrGameWinner, szText, sizeof(szText), GetTeamName(lstEntries[0].second).c_str());
		for (int i = 0; i < nWinners; i++)
		{
			const int nTeam = lstEntries[i].second;
			if (nTeam >= 0 && nTeam < TronTeamRecord::kSpectatorTeam)
				m_aRoundsWon[nTeam]++;
		}
	}
	g_pLTClient->CPrint("ClientTeams: %s", szText);
	if (g_pChatMsgs)
		g_pChatMsgs->AddMessage(szText);
	m_nRevision++;
}

void CTronClientTeams::ResetRoundWins()
{
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aRoundsWon[i] = 0;
	m_nRoundsPlayed = 0;
}
