// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleMPClient.cpp
//
// PURPOSE : The client side of the multiplayer light cycle messages (retail game type 7).
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "LightCycleMPClient.h"
#include "TronClientTeams.h"
#include "LightCycleClientMgr.h"
#include "LightCycleGame.h"
#include "LightCycleSpectator.h"
#include "LightCycleMPShared.h"
#include "LightCycleShared.h"
#include "MsgIDs.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "ClientUtilities.h"
#include "HUDMgr.h"
#include "RetailStrings.h"

namespace
{
	// The CRES strings that the retail handlers show (CSHELL 0x10017460..0x10018550).
	enum
	{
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
		kStrSkipRequested = 3481,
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
	m_bCountdown = false;
	m_bRacerReady = false;
	m_bRacing = false;
	m_nRace = 1;
}

int CLightCycleMPClient::GetTeamOfClient(uint32 nClientId) const
{
	std::map<uint32, int>::const_iterator it = m_mapTeams.find(nClientId);
	return it == m_mapTeams.end() ? kNoTeam : it->second;
}

std::string CLightCycleMPClient::GetTeamName(int nTeam) const
{
	return CTronClientTeams::Instance().GetTeamName(nTeam, m_nMaxTeamSize, m_mapTeams);
}

void CLightCycleMPClient::SendCycleColor() const
{
	CLightCycleGame::Instance().LoadProfile();
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_RIDER_COLOR);
	cMsg.WriteString(CLightCycleGame::Instance().GetPlayerCycle().c_str());
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

// Retail 0x10017bb7 and 0x10017c30.
void CLightCycleMPClient::RequestSkip() const
{
	uint32 nClientId = 0;
	g_pLTClient->GetLocalClientID(&nClientId);
	const int nTeam = GetTeamOfClient(nClientId);
	if (nTeam == kSpectatorTeam || nTeam == kNoTeam)
		return;
	if (!m_bRacing)
	{
		char szText[128];
		LoadString(kStrSkipRequested, szText, sizeof(szText));
		ShowCentre(szText);
	}
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DISC_ARENA);
	cMsg.Writeuint8(kLCMP_SkipRequest);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

int CLightCycleMPClient::GetLocalTeam() const
{
	uint32 nClientId = 0;
	g_pLTClient->GetLocalClientID(&nClientId);
	return GetTeamOfClient(nClientId);
}

void CLightCycleMPClient::PlayResult(bool bWon) const
{
	g_pClientSoundMgr->PlayInterfaceSound(bWon ? "snd\\event\\mp_matchwin.WAV" : "snd\\event\\mp_matchloss.WAV");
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
			m_bCountdown = false;
			m_bRacerReady = false;
			m_bRacing = true;
			pMsg->Readfloat();
			m_nRace = pMsg->Readuint8();
			LoadString(kStrGetReady, szText, sizeof(szText));
			ShowCentre(szText);
			g_pClientSoundMgr->PlayInterfaceSound("snd\\event\\mp_pointstart.WAV");
			break;
		}

		case kLCMP_State:
		{
			m_bCountdown = true;
			m_bRacing = false;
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
			CLightCycleSpectator::Instance().Clear();
			CLightCycleClientMgr::Instance().EndDerezPan();
			m_bRacerReady = true;
			break;

		case kLCMP_RaceResult:
		{
			m_bCountdown = false;
			m_bRacing = false;
			pMsg->Readuint16();
			const uint8 nRace = pMsg->Readuint8();
			const uint8 nWinner = pMsg->Readuint8();
			const uint8 nLeft = pMsg->Readuint8();
			if (nWinner != kNoTeam)
				FormatString(kStrRaceWinner, szText, sizeof(szText), GetTeamName(nWinner).c_str(), (int)nRace);
			else
				LoadString(nLeft ? kStrRaceTie : kStrNoLastRider, szText, sizeof(szText));
			ShowCentre(szText);
			// Retail 0x100176d2.
			PlayResult(nWinner == GetLocalTeam());
			if (nWinner != kNoTeam)
				CTronClientTeams::SayTeamLine(20948, nWinner, m_nMaxTeamSize, 3);
			break;
		}

		case kLCMP_GameResult:
		{
			m_bCountdown = false;
			m_bRacing = false;
			pMsg->Readuint16();
			pMsg->Readuint8();
			const uint8 nWinner = pMsg->Readuint8();
			const uint8 nTied = pMsg->Readuint8();
			if (nTied > 0)
				FormatString(kStrGameTie, szText, sizeof(szText), (int)nTied + 1);
			else
			{
				FormatString(kStrCircuitWinner, szText, sizeof(szText), GetTeamName(nWinner).c_str());
				// Retail 0x100179b1.
				PlayResult(nWinner == kNoTeam || nWinner == GetLocalTeam());
			}
			ShowCentre(szText);
			break;
		}

		case kLCMP_JoinedInProgress:
			LoadString(kStrJoinedInProgress, szText, sizeof(szText));
			ShowCentre(szText);
			break;

		case kLCMP_Spectator:
			if (!pMsg->Readbool())
				CLightCycleSpectator::Instance().Clear();
			else
			{
				m_bRacerReady = false;
				if (!CLightCycleSpectator::Instance().IsWatching())
					CLightCycleSpectator::Instance().Next();
			}
			break;

		// Retail 0x10018290.
		case kLCMP_TeamEliminated:
		{
			const int nTeam = (int)pMsg->Readuint32();
			PlayResult(nTeam != GetLocalTeam());
			CTronClientTeams::SayTeamLine(20924, nTeam, m_nMaxTeamSize, 3);
			break;
		}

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
			SendCycleColor();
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
			CTronClientTeams::ShowPingRefusal(pMsg);
			break;

		default:
			g_pLTClient->CPrint("LightCycleMP client: message 200 with the unknown sub id 0x%02x. The message is ignored.", nSub);
			break;
	}
}
