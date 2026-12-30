// ----------------------------------------------------------------------- //
//
// MODULE  : DiscArenaClient.cpp
//
// PURPOSE : The client side of the retail Disc Arena and Disc Tournament messages.
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "DiscArenaClient.h"
#include "TronPlayerSkin.h"
#include "MultiplayerMovement.h"
#include "PlayerMgr.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "ClientUtilities.h"
#include "HUDMgr.h"
#include "RetailStrings.h"
#include "MsgIDs.h"
#include "TronClientTeams.h"
#include <algorithm>

namespace
{
	// The CRES strings that the retail handlers show (CSHELL 0x1000dcf0..0x10011270).
	enum
	{
		kStrNextLevel = 571,
		kStrNoWinner = 3380,
		kStrVersus = 3456,
		kStrMatchWinner = 3457,
		kStrBegin = 3458,
		kStrPointCountdown = 3459,
		kStrTournamentCountdown = 3460,
		kStrPointWinner = 3461,
		kStrGameCountdown = 3462,
		kStrTeamChange = 3468,
		kStrGameWinner = 3484,
		kStrGameTie = 3485,
		kStrTournamentWinner = 3486,
		kStrBye = 3487,
		kStrOneMatchAway = 3488,
		kStrFinal = 3489,
		kStrGameEnds = 3490,
	};

	float Now() { return g_pLTClient->GetTime(); }

	bool IsTournament() { return g_pGameClientShell->GetGameType() == eGameTypeDiscTournament; }
}

CDiscArenaClient& CDiscArenaClient::Instance()
{
	static CDiscArenaClient s_Instance;
	return s_Instance;
}

CDiscArenaClient::CDiscArenaClient()
{
	m_nTeamRevision = 0;
	Clear();
}

void CDiscArenaClient::Clear()
{
	m_lstMatches.clear();
	m_mapTeams.clear();
	m_setEliminated.clear();
	m_nNumTeams = 0;
	m_nMaxTeamSize = 0;
	m_nTeamRevision++;
	m_fGameEndTime = -1.0f;
	m_nPhase = 0;
}

int CDiscArenaClient::GetTeamOfClient(uint32 nClientId) const
{
	std::map<uint32, int>::const_iterator it = m_mapTeams.find(nClientId);
	return it == m_mapTeams.end() ? kNoTeam : it->second;
}

int CDiscArenaClient::GetLocalTeam() const
{
	uint32 nClientId = 0;
	g_pLTClient->GetLocalClientID(&nClientId);
	return GetTeamOfClient(nClientId);
}

std::string CDiscArenaClient::GetTeamName(int nTeam) const
{
	return CTronClientTeams::Instance().GetTeamName(nTeam, m_nMaxTeamSize, m_mapTeams);
}

bool CDiscArenaClient::IsLocalTeamIn(const MatchInfo& match) const
{
	const int nLocal = GetLocalTeam();
	return nLocal != kNoTeam && (match.nTeam[0] == nLocal || match.nTeam[1] == nLocal);
}

CDiscArenaClient::MatchInfo* CDiscArenaClient::FindMatchOfTeam(int nTeam)
{
	for (size_t i = 0; i < m_lstMatches.size(); i++)
	{
		if (m_lstMatches[i].nTeam[0] == nTeam || m_lstMatches[i].nTeam[1] == nTeam)
			return &m_lstMatches[i];
	}
	return LTNULL;
}

void CDiscArenaClient::ShowLine(const char* szText) const
{
	g_pLTClient->CPrint("DiscArena client: %s", szText);
	if (g_pChatMsgs)
		g_pChatMsgs->AddMessage(szText);
}

void CDiscArenaClient::ShowCentre(const char* szText) const
{
	g_pLTClient->CPrint("DiscArena client: %s", szText);
	if (g_pTransmission)
		g_pTransmission->Show(szText);
}

// Retail 0x1000da80.
void CDiscArenaClient::OnMessage(ILTMessage_Read* pMsg)
{
	char szText[512];
	const uint8 nSub = pMsg->Readuint8();
	switch (nSub)
	{
		case 0x00:
		{
			MultiplayerMovement::SetAirControl(pMsg->Readuint8());
			m_nPhase = pMsg->Readuint8();
			if (!IsTournament())
			{
				const float fLeft = pMsg->Readfloat();
				m_fGameEndTime = fLeft > 0.0f ? Now() + fLeft : -1.0f;
			}
			break;
		}

		case 0x01:
		{
			const bool bQuiet = pMsg->Readbool();
			const bool bClearList = pMsg->Readbool();
			MatchInfo match;
			match.nTeam[0] = pMsg->Readuint8();
			match.nTeam[1] = pMsg->Readuint8();
			match.nScore[0] = pMsg->Readuint8();
			match.nScore[1] = pMsg->Readuint8();
			match.nArena = pMsg->Readuint8();
			match.nPointsPerMatch = pMsg->Readuint8();
			match.bTournament = pMsg->Readuint8() != 0;
			match.nRound = pMsg->Readint8();
			match.nRounds = pMsg->Readint8();
			match.fEndTime = Now() + pMsg->Readfloat();
			if (bClearList)
				m_lstMatches.clear();
			// Retail puts the local team in side 0.
			if (match.nTeam[1] == GetLocalTeam())
			{
				std::swap(match.nTeam[0], match.nTeam[1]);
				std::swap(match.nScore[0], match.nScore[1]);
			}
			m_lstMatches.push_back(match);
			if (!bQuiet && IsLocalTeamIn(match))
			{
				g_pPlayerMgr->SetFrozen(true);
				FormatString(kStrVersus, szText, sizeof(szText), GetTeamName(match.nTeam[0]).c_str(), GetTeamName(match.nTeam[1]).c_str());
				ShowLine(szText);
				g_pClientSoundMgr->PlayInterfaceSound("snd\\event\\mp_matchstart.wav");
			}
			break;
		}

		case 0x02:
		{
			const int nWinner = pMsg->Readuint8();
			for (size_t i = 0; i < m_lstMatches.size(); i++)
			{
				if (m_lstMatches[i].nTeam[0] != nWinner && m_lstMatches[i].nTeam[1] != nWinner)
					continue;
				if (IsTournament())
					m_setEliminated.insert(m_lstMatches[i].nTeam[0] == nWinner ? m_lstMatches[i].nTeam[1] : m_lstMatches[i].nTeam[0]);
				if (IsLocalTeamIn(m_lstMatches[i]))
				{
					FormatString(kStrMatchWinner, szText, sizeof(szText), GetTeamName(nWinner).c_str());
					ShowLine(szText);
					if (!CTronClientTeams::SayTeamLine(20876, nWinner, m_nMaxTeamSize, 6))
						g_pClientSoundMgr->PlayInterfaceSound(nWinner == GetLocalTeam() ? "snd\\event\\mp_matchwin.WAV" : "snd\\event\\mp_matchloss.WAV");
				}
				m_lstMatches.erase(m_lstMatches.begin() + i);
				break;
			}
			break;
		}

		case 0x03:
		{
			g_pPlayerMgr->SetFrozen(false);
			LoadString(kStrBegin, szText, sizeof(szText));
			ShowLine(szText);
			CTronClientTeams::SayLine(CTronClientTeams::kLineGo);
			break;
		}

		case 0x04:
		{
			const int nRefTeam = pMsg->Readuint8();
			const uint8 nRefScore = pMsg->Readuint8();
			const uint8 nOtherScore = pMsg->Readuint8();
			const bool bAnnounce = pMsg->Readbool();
			const int nPointWinner = pMsg->Readuint8();
			MatchInfo* pMatch = FindMatchOfTeam(nPointWinner);
			if (!pMatch)
				break;
			const bool bRefFirst = (pMatch->nTeam[0] == nRefTeam);
			pMatch->nScore[0] = bRefFirst ? nRefScore : nOtherScore;
			pMatch->nScore[1] = bRefFirst ? nOtherScore : nRefScore;
			if (IsLocalTeamIn(*pMatch))
			{
				if (bAnnounce)
				{
					FormatString(kStrPointWinner, szText, sizeof(szText), GetTeamName(nPointWinner).c_str());
					ShowLine(szText);
				}
				g_pPlayerMgr->SetFrozen(true);
			}
			break;
		}

		case 0x05:
		{
			uint8 aCount[3];
			for (int i = 0; i < 3; i++)
				aCount[i] = pMsg->Readuint8();
			std::vector<int> lstWinners;
			for (int i = 0; i < aCount[0]; i++)
				lstWinners.push_back(pMsg->Readuint8());
			for (int i = 0; i < aCount[1] + aCount[2]; i++)
				pMsg->Readuint8();
			m_fGameEndTime = -1.0f;
			szText[0] = '\0';
			if (IsTournament())
			{
				if (lstWinners.size() == 1)
				{
					FormatString(kStrTournamentWinner, szText, sizeof(szText), GetTeamName(lstWinners[0]).c_str());
					CTronClientTeams::SayTeamLine(20892, lstWinners[0], m_nMaxTeamSize, 6);
				}
			}
			else if (lstWinners.size() > 1)
				FormatString(kStrGameTie, szText, sizeof(szText), (int)lstWinners.size());
			else if (lstWinners.size() == 1)
				FormatString(kStrGameWinner, szText, sizeof(szText), GetTeamName(lstWinners[0]).c_str());
			if (!szText[0])
				LoadString(kStrNoWinner, szText, sizeof(szText));
			ShowLine(szText);
			break;
		}

		case 0x06:
		{
			const int nSeconds = pMsg->Readuint16();
			if (nSeconds <= 3)
			{
				if (nSeconds == 3)
					CTronClientTeams::SayLine(CTronClientTeams::kLineThreeSeconds);
				FormatString(kStrPointCountdown, szText, sizeof(szText), nSeconds);
				ShowLine(szText);
			}
			break;
		}

		case 0x07:
		{
			const int nSeconds = pMsg->Readuint16();
			m_fGameEndTime = -1.0f;
			m_setEliminated.clear();
			if (nSeconds > 0)
			{
				FormatString(IsTournament() ? kStrTournamentCountdown : kStrGameCountdown, szText, sizeof(szText), nSeconds);
				ShowLine(szText);
				if (nSeconds <= 5)
					g_pClientSoundMgr->PlayInterfaceSound("snd\\event\\mp_countdown.WAV");
			}
			break;
		}

		case 0x08:
		{
			if (IsTournament())
				m_nPhase = pMsg->Readuint8();
			else
			{
				const float fLeft = pMsg->Readfloat();
				m_fGameEndTime = fLeft > 0.0f ? Now() + fLeft : -1.0f;
			}
			break;
		}

		case 0x09:
		{
			if (IsTournament())
			{
				const int nTeamA = pMsg->Readuint8();
				const int nTeamB = pMsg->Readuint8();
				const int nArena = pMsg->Readuint8();
				FormatString(kStrFinal, szText, sizeof(szText), GetTeamName(nTeamA).c_str(), GetTeamName(nTeamB).c_str());
				// Retail 0x1000f2ac.
				CTronClientTeams::SayLine(20998 + nArena);
			}
			else if (pMsg->Readbool())
				FormatString(kStrOneMatchAway, szText, sizeof(szText), GetTeamName(pMsg->Readuint8()).c_str());
			else
				FormatString(kStrGameEnds, szText, sizeof(szText), (int)pMsg->Readuint8());
			ShowCentre(szText);
			break;
		}

		case 0x0a:
			LoadString(kStrBye, szText, sizeof(szText));
			ShowLine(szText);
			break;

		case 0x0b:
			g_pPlayerMgr->SetFrozen(pMsg->Readbool());
			break;

		// Retail 0x10017f60.
		case 0x50:
			m_nNumTeams = pMsg->Readuint8();
			m_nMaxTeamSize = pMsg->Readuint8();
			m_nTeamRevision++;
			break;

		case 0x51:
		{
			const uint32 nClientId = pMsg->Readuint32();
			const int nTeam = pMsg->Readuint8();
			m_mapTeams[nClientId] = nTeam;
			UpdateTronHandSkins();
			uint32 nLocalId = 0;
			g_pLTClient->GetLocalClientID(&nLocalId);
			if (nClientId == nLocalId)
				g_pPlayerMgr->SetFrozen(false);
			m_nTeamRevision++;
			const char* szPlayer = g_pInterfaceMgr->GetClientInfoMgr()->GetPlayerName(nClientId);
			if (nTeam != kNoTeam)
			{
				FormatString(kStrTeamChange, szText, sizeof(szText), szPlayer ? szPlayer : "", GetTeamName(nTeam).c_str());
				ShowCentre(szText);
			}
			break;
		}

		case 0x53:
			CTronClientTeams::ShowPingRefusal(pMsg);
			break;

		case 0x65:
			LoadRetailString(kStrNextLevel, szText, sizeof(szText));
			ShowLine(szText);
			break;

		default:
			g_pLTClient->CPrint("DiscArena client: message 200 with the unknown sub id 0x%02x. The message is ignored.", nSub);
			break;
	}
}
