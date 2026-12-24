// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleMPClient.cpp
//
// PURPOSE : The client side of the multiplayer light cycle messages (retail game type 7).
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "LightCycleMPClient.h"
#include "LightCycleMPShared.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "ClientUtilities.h"
#include "HUDMgr.h"

namespace
{
	// The CRES strings that the retail handlers show (CSHELL 0x10017460..0x10018550).
	enum
	{
		kStrPingTooHigh = 335,
		kStrJoinedInProgress = 2566,
		kStrTeamChange = 3468,
		kStrGetReady = 3469,
		kStrWaitingForPlayers = 3470,
		kStrNearWin = 3472,
		kStrNoLastRider = 3473,
		kStrRaceTie = 3474,
		kStrLastRaceLead = 3476,
		kStrLastRaceTie = 3477,
		kStrCyclists = 3478,
		kStrRaceWinner = 3479,
		kStrCircuitWinner = 3480,
		kStrGameTie = 3485,
		kStrGameEnds = 3490,
	};
}

CLightCycleMPClient& CLightCycleMPClient::Instance()
{
	static CLightCycleMPClient s_Instance;
	return s_Instance;
}

CLightCycleMPClient::CLightCycleMPClient()
{
	m_nTeamRevision = 0;
	Clear();
}

void CLightCycleMPClient::Clear()
{
	m_mapTeams.clear();
	m_nNumTeams = 0;
	m_nMaxTeamSize = 0;
	m_nTeamRevision++;
	m_bSpectator = false;
	m_nRace = 1;
}

int CLightCycleMPClient::GetTeamOfClient(uint32 nClientId) const
{
	std::map<uint32, int>::const_iterator it = m_mapTeams.find(nClientId);
	return it == m_mapTeams.end() ? kNoTeam : it->second;
}

// Retail 0x100f1410 gives the team name. As in Disc Arena, the port names a team by its players.
std::string CLightCycleMPClient::GetTeamName(int nTeam) const
{
	std::string sName;
	for (std::map<uint32, int>::const_iterator it = m_mapTeams.begin(); it != m_mapTeams.end(); ++it)
	{
		if (it->second != nTeam)
			continue;
		const char* szPlayer = g_pInterfaceMgr->GetClientInfoMgr()->GetPlayerName(it->first);
		if (!szPlayer || !szPlayer[0])
			continue;
		if (!sName.empty())
			sName += " & ";
		sName += szPlayer;
	}
	if (sName.empty())
	{
		char szTeam[32];
		LTSNPrintF(szTeam, sizeof(szTeam), "%d", nTeam + 1);
		sName = szTeam;
	}
	return sName;
}

void CLightCycleMPClient::ShowLine(const char* szText) const
{
	g_pLTClient->CPrint("LightCycleMP client: %s", szText);
	if (g_pChatMsgs)
		g_pChatMsgs->AddMessage(szText);
}

void CLightCycleMPClient::ShowCentre(const char* szText) const
{
	g_pLTClient->CPrint("LightCycleMP client: %s", szText);
	if (g_pTransmission)
		g_pTransmission->Show(szText);
}

// Retail 0x100172a0.
void CLightCycleMPClient::OnMessage(ILTMessage_Read* pMsg)
{
	char szText[512];
	const uint8 nSub = pMsg->Readuint8();
	switch (nSub)
	{
		case kLCMP_RaceStart:
		{
			pMsg->Readfloat();
			m_nRace = pMsg->Readuint8();
			LoadString(kStrGetReady, szText, sizeof(szText));
			ShowCentre(szText);
			break;
		}

		case kLCMP_State:
		{
			const uint8 nRacers = pMsg->Readuint8();
			const uint16 nSeconds = pMsg->Readuint16();
			FormatString(kStrCyclists, szText, sizeof(szText), (int)nRacers);
			ShowLine(szText);
			// Retail shows the seconds on the HUD timer with the label 3470. The port shows the label and the seconds.
			if (nSeconds > 0)
			{
				char szLabel[256];
				LoadString(kStrWaitingForPlayers, szLabel, sizeof(szLabel));
				LTSNPrintF(szText, sizeof(szText), "%s: %u", szLabel, (uint32)nSeconds);
				ShowCentre(szText);
			}
			break;
		}

		case kLCMP_RacerReady:
			m_bSpectator = false;
			break;

		case kLCMP_RaceResult:
		{
			pMsg->Readuint16();
			const uint8 nRace = pMsg->Readuint8();
			const uint8 nWinner = pMsg->Readuint8();
			const uint8 nLeft = pMsg->Readuint8();
			if (nWinner != kNoTeam)
				FormatString(kStrRaceWinner, szText, sizeof(szText), GetTeamName(nWinner).c_str(), (int)nRace);
			else
				LoadString(nLeft ? kStrRaceTie : kStrNoLastRider, szText, sizeof(szText));
			ShowCentre(szText);
			break;
		}

		case kLCMP_GameResult:
		{
			pMsg->Readuint16();
			pMsg->Readuint8();
			const uint8 nWinner = pMsg->Readuint8();
			const uint8 nTied = pMsg->Readuint8();
			if (nTied > 0)
				FormatString(kStrGameTie, szText, sizeof(szText), (int)nTied + 1);
			else
				FormatString(kStrCircuitWinner, szText, sizeof(szText), GetTeamName(nWinner).c_str());
			ShowCentre(szText);
			break;
		}

		case kLCMP_JoinedInProgress:
			LoadString(kStrJoinedInProgress, szText, sizeof(szText));
			ShowCentre(szText);
			break;

		case kLCMP_Spectator:
			m_bSpectator = pMsg->Readbool() != false;
			break;

		case kLCMP_TeamEliminated:
			pMsg->Readuint32();
			break;

		case kLCMP_TimeWarning:
			FormatString(kStrGameEnds, szText, sizeof(szText), (int)pMsg->Readuint8());
			ShowLine(szText);
			break;

		case kLCMP_LastRace:
		{
			const uint8 nLead = pMsg->Readuint8();
			const uint8 nTied = pMsg->Readuint8();
			if (nTied > 0)
				FormatString(kStrLastRaceTie, szText, sizeof(szText), (int)nTied + 1);
			else
				FormatString(kStrLastRaceLead, szText, sizeof(szText), GetTeamName(nLead).c_str());
			ShowLine(szText);
			break;
		}

		case kLCMP_NearWin:
		{
			const uint8 nTeam = pMsg->Readuint8();
			const int16 nLeft = (int16)pMsg->Readuint16();
			FormatString(kStrNearWin, szText, sizeof(szText), GetTeamName(nTeam).c_str(), (int)nLeft);
			ShowLine(szText);
			break;
		}

		case kLCMP_TeamTable:
			m_nNumTeams = pMsg->Readuint8();
			m_nMaxTeamSize = pMsg->Readuint8();
			m_nTeamRevision++;
			break;

		case kLCMP_TeamChange:
		{
			const uint32 nClientId = pMsg->Readuint32();
			const int nTeam = pMsg->Readuint8();
			m_mapTeams[nClientId] = nTeam;
			m_nTeamRevision++;
			const char* szPlayer = g_pInterfaceMgr->GetClientInfoMgr()->GetPlayerName(nClientId);
			if (nTeam != kSpectatorTeam && szPlayer && szPlayer[0])
			{
				FormatString(kStrTeamChange, szText, sizeof(szText), szPlayer, GetTeamName(nTeam).c_str());
				ShowLine(szText);
			}
			break;
		}

		case kLCMP_PingTooHigh:
		{
			const int nPing = pMsg->Readuint16();
			const int nMaxPing = pMsg->Readuint16();
			FormatString(kStrPingTooHigh, szText, sizeof(szText), nPing, nMaxPing);
			ShowLine(szText);
			break;
		}

		default:
			g_pLTClient->CPrint("LightCycleMP client: message 200 with the unknown sub id 0x%02x. The message is ignored.", nSub);
			break;
	}
}
