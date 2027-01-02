// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleMPRules.cpp
//
// PURPOSE : The rules of the multiplayer light cycle game (retail game type 7)
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "LightCycleMPRules.h"
#include "LightCycleMPShared.h"
#include "LightCycleShared.h"
#include "LightCycleButeMgr.h"
#include "LightCycleMgr.h"
#include "TronPlayerObj.h"
#include "GameStartPoint.h"
#include "SpectatorObject.h"
#include "GameServerShell.h"
#include "ServerMissionMgr.h"
#include "MsgIDs.h"
#include "TronTeamRecord.h"
#include <algorithm>
#include <stdio.h>

CLightCycleMPRules* CLightCycleMPRules::s_pInstance = LTNULL;

namespace
{
	// Retail ctor 0x10054910: +0x4c countdown before a race, +0x54 pause after a race, +0x58 pause after a game.
	const float kCountdownTime = 5.0f;
	const float kRaceOverTime = 10.0f;
	const float kGameOverTime = 10.0f;
	// Retail 0x100553dd: the ping check runs each 0.5 s (rules +0xa8 keeps the last check). More than kMaxPingStrikes
	// strikes make the player
	// a spectator (0x10055424).
	const float kPingCheckTime = 0.5f;
	const uint8 kMaxPingStrikes = 10;

	// Retail 0x1006379b: the colour of a player who sent none.
	const char* const kDefaultCycleColor = "LightCycleBlue";

	HCLIENT GetClientOf(uint32 nClientId)
	{
		HCLIENT hClient = g_pLTServer->GetNextClient(LTNULL);
		while (hClient)
		{
			if (g_pLTServer->GetClientID(hClient) == nClientId)
				return hClient;
			hClient = g_pLTServer->GetNextClient(hClient);
		}
		return LTNULL;
	}

	uint32 GetClientIdOf(const CPlayerObj* pPlayer)
	{
		HCLIENT hClient = pPlayer ? const_cast<CPlayerObj*>(pPlayer)->GetClient() : LTNULL;
		return hClient ? g_pLTServer->GetClientID(hClient) : (uint32)-1;
	}

	// Retail 0x10056250 and 0x1005652b: the riders go through a player who only watches.
	void SetSolid(CPlayerObj* pPlayer, bool bSolid)
	{
		g_pCommonLT->SetObjectFlags(pPlayer->m_hObject, OFT_Flags, bSolid ? FLAG_SOLID : 0, FLAG_SOLID);
	}

	void StartMessage(CAutoMessage& cMsg, uint8 nSub)
	{
		cMsg.Writeuint8(MID_DISC_ARENA);
		cMsg.Writeuint8(nSub);
	}
}

CLightCycleMPRules::CLightCycleMPRules()
{
	s_pInstance = this;
	m_nNumMaps = 1;
	m_nNumTeams = 0;
	m_nNumRacers = 0;
	m_nRacersAlive = 0;
	for (int i = 0; i < kMaxRacers; i++)
		m_aRacers[i].pPlayer = LTNULL;
	for (int i = 0; i < kSpectatorTeam; i++)
	{
		m_aTeams[i].nScore = 0;
		m_aTeams[i].nRaceWins = 0;
		m_aTeams[i].bEliminated = false;
	}
	m_eState = kState_Idle;
	m_fStateStart = 0.0f;
	m_fStateWait = 0.0f;
	m_nRace = 1;
	m_fGameStart = 0.0f;
	m_bGameTimeStarted = false;
	m_nWarning = 30;
	m_nRaceWinner = kNoTeam;
	m_nTiedTeams = 0;
	m_nEndReason = 0;
	m_fLastPingCheck = 0.0f;
}

CLightCycleMPRules::~CLightCycleMPRules()
{
	if (s_pInstance == this)
		s_pInstance = LTNULL;
}

// Retail init 0x10054aa0: copies the option block, sets the speed and the trail length, and sizes the teams
// (CTeamMgr 0x10133340: MaxPlayers / MaxTeamSize teams).
void CLightCycleMPRules::Init(const LightCycleMPGameOptions& options, uint32 nNumMaps)
{
	m_Options = options;
	m_nNumMaps = nNumMaps ? nNumMaps : 1;
	uint8 nTeamSize = m_Options.nMaxTeamSize ? m_Options.nMaxTeamSize : 1;
	m_nNumTeams = LTCLAMP(m_Options.nMaxPlayers / nTeamSize, 1, (int)kSpectatorTeam);

	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	pButes->SetGameSettings(pButes->GetGameSpeedScalar(m_Options.nGameSpeed), pButes->GetTrailLengthValue(m_Options.nTrailLength));
	pButes->SetColorMods(false);
	g_pLTServer->CPrint("LightCycleMP: %d teams of %d, %d races, %d points, %d min, speed %u (x%.2f), trail %u (%.0f), %u maps.",
		m_nNumTeams, (int)nTeamSize, (int)m_Options.nTotalRaces, (int)m_Options.nTotalPoints, (int)m_Options.nTotalTime,
		m_Options.nGameSpeed, pButes->GetSpeedScalar(), m_Options.nTrailLength, pButes->GetTrailLengthValue(m_Options.nTrailLength), m_nNumMaps);
}

void CLightCycleMPRules::OnLevelStart()
{
	for (int i = 0; i < kMaxRacers; i++)
		m_aRacers[i].pPlayer = LTNULL;
	m_nNumRacers = 0;
	m_nRacersAlive = 0;
	m_lstTakenPoints.clear();
	for (uint32 i = 0; i < m_lstClients.size(); i++)
	{
		m_lstClients[i].bWaiting = false;
		m_lstClients[i].bSpectator = false;
	}
	m_eState = kState_Idle;
	// Retail makes new player objects in a new world: their scores (+0x3194) start at zero.
	ResetScores();
}

void CLightCycleMPRules::OnLevelEnd()
{
	for (int i = 0; i < kMaxRacers; i++)
		m_aRacers[i].pPlayer = LTNULL;
	m_nNumRacers = 0;
	m_lstTakenPoints.clear();
}

float CLightCycleMPRules::GetNow() const
{
	return g_pLTServer->GetTime();
}

float CLightCycleMPRules::GetElapsedGameTime() const
{
	return m_bGameTimeStarted ? GetNow() - m_fGameStart : 0.0f;
}

int CLightCycleMPRules::FindRacer(const CPlayerObj* pPlayer) const
{
	if (!pPlayer) return -1;
	for (int i = 0; i < kMaxRacers; i++)
	{
		if (m_aRacers[i].pPlayer == pPlayer)
			return i;
	}
	return -1;
}

CLightCycleMPRules::ClientInfo* CLightCycleMPRules::FindClient(uint32 nClientId)
{
	for (uint32 i = 0; i < m_lstClients.size(); i++)
	{
		if (m_lstClients[i].nClientId == nClientId)
			return &m_lstClients[i];
	}
	return LTNULL;
}

const CLightCycleMPRules::ClientInfo* CLightCycleMPRules::FindClient(uint32 nClientId) const
{
	return const_cast<CLightCycleMPRules*>(this)->FindClient(nClientId);
}

// Retail 0x100571e0: a new client starts on the spectator team (16).
CLightCycleMPRules::ClientInfo& CLightCycleMPRules::GetClient(uint32 nClientId)
{
	ClientInfo* pInfo = FindClient(nClientId);
	if (pInfo) return *pInfo;
	ClientInfo info;
	info.nClientId = nClientId;
	info.nTeam = kSpectatorTeam;
	info.bWaiting = false;
	info.bSpectator = false;
	info.nScore = 0;
	info.nKills = 0;
	info.nSelfKills = 0;
	info.nRaceWins = 0;
	info.nPingStrikes = 0;
	info.sCycleColor = kDefaultCycleColor;
	m_lstClients.push_back(info);
	return m_lstClients.back();
}

int CLightCycleMPRules::GetTeamOfClient(uint32 nClientId) const
{
	const ClientInfo* pInfo = FindClient(nClientId);
	return pInfo ? pInfo->nTeam : kNoTeam;
}

int CLightCycleMPRules::GetTeamOfPlayer(const CPlayerObj* pPlayer) const
{
	return GetTeamOfClient(GetClientIdOf(pPlayer));
}

bool CLightCycleMPRules::HasTeam(uint32 nClientId) const
{
	int nTeam = GetTeamOfClient(nClientId);
	return nTeam >= 0 && nTeam < m_nNumTeams;
}

// Retail 0x100555f0 and 0x10055620.
void CLightCycleMPRules::OnPlayerAdded(CPlayerObj* pPlayer)
{
	if (!pPlayer || !pPlayer->GetClient()) return;
	uint32 nClientId = GetClientIdOf(pPlayer);
	GetClient(nClientId);
	SendGameSettings(pPlayer->GetClient());
	SendTeams(pPlayer->GetClient());
	AddToGame(pPlayer);
	UpdateScores(pPlayer);
	for (uint32 i = 0; i < m_lstClients.size(); i++)
		SendRecord(m_lstClients[i].nClientId, pPlayer->GetClient());
	SendState(pPlayer->GetClient());
}

void CLightCycleMPRules::AddToGame(CPlayerObj* pPlayer)
{
	uint32 nClientId = GetClientIdOf(pPlayer);
	if (!HasTeam(nClientId))
	{
		MakeSpectator(pPlayer);
		return;
	}
	if (m_eState == kState_Idle || m_eState == kState_Countdown)
	{
		if (AddRacer(pPlayer, true))
			StartCountdown();
		else
			MakeWaiting(pPlayer);
		return;
	}

	// Retail sub id 0x1e: the player joined a race in progress (CRES 2566) and waits for the next race.
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_JoinedInProgress);
	g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
	MakeWaiting(pPlayer);
}

// Retail 0x10056210: a player without a team watches.
void CLightCycleMPRules::MakeSpectator(CPlayerObj* pPlayer)
{
	ClientInfo& info = GetClient(GetClientIdOf(pPlayer));
	info.bWaiting = false;
	info.bSpectator = true;
	EndCycle(pPlayer);
	SetSolid(pPlayer, false);
	pPlayer->SetSpectatorFlag(true);
	g_pLTServer->CPrint("LightCycleMP: client %u watches (no team).", info.nClientId);
	SendSpectator(pPlayer, true);
}

// Retail 0x10056370: a player with a team waits for a free racer slot.
void CLightCycleMPRules::MakeWaiting(CPlayerObj* pPlayer)
{
	ClientInfo& info = GetClient(GetClientIdOf(pPlayer));
	info.bSpectator = false;
	if (!info.bWaiting)
	{
		info.bWaiting = true;
		g_pLTServer->CPrint("LightCycleMP: client %u waits for the next race.", info.nClientId);
	}
	EndCycle(pPlayer);
	SetSolid(pPlayer, false);
	pPlayer->SetSpectatorFlag(false);
	SendSpectator(pPlayer, true);
}

// The load message makes the player solid again (CPlayerObj::SetClientLoaded).
void CLightCycleMPRules::OnClientLoaded(CPlayerObj* pPlayer)
{
	const ClientInfo* pInfo = FindClient(GetClientIdOf(pPlayer));
	if (pInfo && (pInfo->bSpectator || pInfo->bWaiting))
		SetSolid(pPlayer, false);
}

// Retail 0x100564c0: the player takes a free racer slot. With bRespawn, the player respawns at a start point of
// the multiplayer light cycle game and the client gets sub id 0x17.
bool CLightCycleMPRules::AddRacer(CPlayerObj* pPlayer, bool bRespawn)
{
	if (FindRacer(pPlayer) >= 0) return true;
	int nSlot = -1;
	for (int i = 0; i < kMaxRacers && nSlot < 0; i++)
	{
		if (!m_aRacers[i].pPlayer) nSlot = i;
	}
	if (nSlot < 0) return false;

	Racer& racer = m_aRacers[nSlot];
	racer.pPlayer = pPlayer;
	racer.nClientId = GetClientIdOf(pPlayer);
	racer.bDerezzed = false;
	racer.nRaceScore = 0;
	racer.nKills = 0;
	racer.nSelfKills = 0;
	m_nNumRacers++;

	ClientInfo& info = GetClient(racer.nClientId);
	info.bWaiting = false;
	info.bSpectator = false;
	SetSolid(pPlayer, true);
	pPlayer->SetSpectatorFlag(false);
	g_pLTServer->CPrint("LightCycleMP: client %u races in slot %d (%d racers).", racer.nClientId, nSlot, (int)m_nNumRacers);

	if (bRespawn)
	{
		pPlayer->Respawn();
		SendSpectator(pPlayer, false);
		CAutoMessage cMsg;
		StartMessage(cMsg, kLCMP_RacerReady);
		g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
	}
	return true;
}

void CLightCycleMPRules::RemoveRacer(int nSlot)
{
	Racer& racer = m_aRacers[nSlot];
	if (!racer.pPlayer) return;
	if (m_eState == kState_Racing)
		OnCycleCrash(racer.pPlayer, LTNULL, false);
	racer.pPlayer = LTNULL;
	if (m_nNumRacers) m_nNumRacers--;
}

// Retail 0x10057210 and 0x100557c0.
void CLightCycleMPRules::OnClientExit(HCLIENT hClient)
{
	if (!hClient) return;
	uint32 nClientId = g_pLTServer->GetClientID(hClient);
	for (int i = 0; i < kMaxRacers; i++)
	{
		if (m_aRacers[i].pPlayer && m_aRacers[i].nClientId == nClientId)
		{
			RemoveRacer(i);
			g_pLTServer->CPrint("LightCycleMP: client %u left the race.", nClientId);
		}
	}
	SendState(LTNULL);
}

void CLightCycleMPRules::OnClientRemoved(HCLIENT hClient)
{
	if (!hClient) return;
	uint32 nClientId = g_pLTServer->GetClientID(hClient);
	for (uint32 i = 0; i < m_lstClients.size(); i++)
	{
		if (m_lstClients[i].nClientId != nClientId) continue;
		m_lstClients.erase(m_lstClients.begin() + i);
		g_pLTServer->CPrint("LightCycleMP: client %u left the game.", nClientId);
		break;
	}
}

// Retail client sub id 0x51 (client id, team), as in Disc Arena (0x10049910): a full team or a bad team id
// keeps the old team.
bool CLightCycleMPRules::OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	uint8 nSub = pMsg->Readuint8();
	if (nSub == kLCMP_SkipRequest)
	{
		if (hSender)
			RequestSkip(g_pLTServer->GetClientID(hSender));
		return true;
	}
	if (nSub != kLCMP_TeamChange)
	{
		g_pLTServer->CPrint("LightCycleMP: unknown client sub id 0x%x.", (int)nSub);
		return false;
	}
	uint32 nClientId = pMsg->Readuint32();
	int nTeam = (int)pMsg->Readuint8();
	if (hSender && nClientId != g_pLTServer->GetClientID(hSender))
	{
		g_pLTServer->CPrint("LightCycleMP: client %u asks a team for client %u. Refused.", g_pLTServer->GetClientID(hSender), nClientId);
		return true;
	}
	ChangeTeam(nClientId, nTeam);
	return true;
}

// Retail 0x100560ae: the countdown and the pauses end when all the racers ask for it.
void CLightCycleMPRules::RequestSkip(uint32 nClientId)
{
	if (m_eState == kState_Idle || m_eState == kState_Racing)
		return;
	bool bRacer = false;
	for (int i = 0; i < kMaxRacers; i++)
		bRacer |= m_aRacers[i].pPlayer && m_aRacers[i].nClientId == nClientId;
	if (!bRacer || std::find(m_lstSkipClients.begin(), m_lstSkipClients.end(), nClientId) != m_lstSkipClients.end())
		return;
	m_lstSkipClients.push_back(nClientId);
	g_pLTServer->CPrint("LightCycleMP: client %u asks to skip the wait (%d of %d).", nClientId, (int)m_lstSkipClients.size(), (int)m_nNumRacers);
	if (m_lstSkipClients.size() != m_nNumRacers)
		return;
	m_fStateWait = 0.0f;
	m_lstSkipClients.clear();
}

void CLightCycleMPRules::ChangeTeam(uint32 nClientId, int nTeam)
{
	if (nTeam != kSpectatorTeam && (nTeam < 0 || nTeam >= m_nNumTeams))
	{
		g_pLTServer->CPrint("LightCycleMP: team %d does not exist (%d teams).", nTeam, m_nNumTeams);
		return;
	}
	if (nTeam != kSpectatorTeam)
	{
		int nMembers = 0;
		for (uint32 i = 0; i < m_lstClients.size(); i++)
		{
			if (m_lstClients[i].nTeam == nTeam && m_lstClients[i].nClientId != nClientId) nMembers++;
		}
		if (nMembers >= LTMAX(1, (int)m_Options.nMaxTeamSize))
		{
			g_pLTServer->CPrint("LightCycleMP: team %d is full.", nTeam);
			return;
		}
	}

	ClientInfo& info = GetClient(nClientId);
	if (info.nTeam == nTeam) return;
	const int nOldTeam = info.nTeam;
	info.nTeam = nTeam;
	g_pLTServer->CPrint("LightCycleMP: client %u is on team %d.", nClientId, nTeam);

	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_TeamChange);
	cMsg.Writeuint32(nClientId);
	cMsg.Writeuint8((uint8)nTeam);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	SendTeamUpdate(nOldTeam, LTNULL);
	SendTeamUpdate(nTeam, LTNULL);

	HCLIENT hClient = GetClientOf(nClientId);
	CPlayerObj* pPlayer = hClient ? (CPlayerObj*)g_pLTServer->GetClientUserData(hClient) : LTNULL;
	if (!pPlayer) return;
	int nSlot = FindRacer(pPlayer);
	if (nTeam == kSpectatorTeam)
	{
		if (nSlot >= 0) RemoveRacer(nSlot);
		MakeSpectator(pPlayer);
		return;
	}
	if (nSlot < 0)
		AddToGame(pPlayer);
}

// Retail 0x10056680: the countdown of WaitForPlayersTime before the first race.
void CLightCycleMPRules::StartCountdown()
{
	m_eState = kState_Countdown;
	m_fStateWait = (float)m_Options.nWaitForPlayersTime;
	m_fStateStart = GetNow();
	SendState(LTNULL);
}

// Retail 0x10056f40: the racers of the next race take the free slots, respawn at the start points, and wait
// for the countdown.
void CLightCycleMPRules::SetupRace()
{
	m_lstTakenPoints.clear();
	m_lstSkipClients.clear();
	for (uint32 i = 0; i < m_lstClients.size() && m_nNumRacers < kMaxRacers; i++)
	{
		if (!m_lstClients[i].bWaiting) continue;
		HCLIENT hClient = GetClientOf(m_lstClients[i].nClientId);
		CPlayerObj* pPlayer = hClient ? (CPlayerObj*)g_pLTServer->GetClientUserData(hClient) : LTNULL;
		if (pPlayer) AddRacer(pPlayer, false);
	}
	for (int i = 0; i < kSpectatorTeam; i++)
		m_aTeams[i].bEliminated = false;

	if (!m_nNumRacers)
	{
		m_eState = kState_Idle;
		SendState(LTNULL);
		return;
	}

	for (int i = 0; i < kMaxRacers; i++)
	{
		Racer& racer = m_aRacers[i];
		if (!racer.pPlayer) continue;
		EndCycle(racer.pPlayer);
		racer.bDerezzed = false;
		racer.nRaceScore = 0;
		racer.nKills = 0;
		racer.nSelfKills = 0;
		racer.pPlayer->Respawn();
		UpdateScores(racer.pPlayer);
		SendSpectator(racer.pPlayer, false);
		CAutoMessage cMsg;
		StartMessage(cMsg, kLCMP_RacerReady);
		g_pLTServer->SendToClient(cMsg.Read(), racer.pPlayer->GetClient(), MESSAGE_GUARANTEED);
	}

	m_eState = kState_Countdown;
	m_fStateWait = kCountdownTime;
	m_fStateStart = GetNow();
	SendState(LTNULL);
	g_pLTServer->CPrint("LightCycleMP: race %d, %d racers, starts in %.0f s.", (int)m_nRace, (int)m_nNumRacers, kCountdownTime);
}

// Retail 0x10054be0: the race starts, the racers get their cycles, and sub id 0x15 tells the time left and the race.
void CLightCycleMPRules::StartRace()
{
	m_eState = kState_Racing;
	if (!m_bGameTimeStarted && m_Options.nTotalTime > 0)
	{
		m_fGameStart = GetNow();
		m_bGameTimeStarted = true;
		m_nWarning = 30;
	}

	float fTimeLeft = 0.0f;
	if (m_Options.nTotalTime > 0)
		fTimeLeft = (float)m_Options.nTotalTime * 60.0f - GetElapsedGameTime();
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_RaceStart);
	cMsg.Writefloat(fTimeLeft);
	cMsg.Writeuint8(m_nRace);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);

	m_nRacersAlive = 0;
	for (int i = 0; i < kMaxRacers; i++)
	{
		if (!m_aRacers[i].pPlayer) continue;
		StartCycle(m_aRacers[i].pPlayer);
		m_nRacersAlive++;
	}
	g_pLTServer->CPrint("LightCycleMP: race %d starts with %d racers.", (int)m_nRace, (int)m_nRacersAlive);
}

void CLightCycleMPRules::StartCycle(CPlayerObj* pPlayer)
{
	CTronPlayerObj* pTron = dynamic_cast<CTronPlayerObj*>(pPlayer);
	int nSlot = FindRacer(pPlayer);
	if (!pTron || nSlot < 0) return;
	pTron->GetLightCyclePlayer().StartMultiplayer(GetClient(m_aRacers[nSlot].nClientId).sCycleColor.c_str());
}

// Retail 0x1005211d and 0x10068d00: the colour must be in Attributes\LightCycles.txt.
void CLightCycleMPRules::SetCycleColor(HCLIENT hClient, const char* szColor)
{
	const uint32 nClientId = g_pLTServer->GetClientID(hClient);
	if (!CLightCycleButeMgr::Instance()->GetColor(szColor))
	{
		g_pLTServer->CPrint("LightCycleMP: client %u asks for the unknown cycle colour %s.", nClientId, szColor);
		return;
	}
	GetClient(nClientId).sCycleColor = szColor;
	g_pLTServer->CPrint("LightCycleMP: client %u rides %s.", nClientId, szColor);
}

void CLightCycleMPRules::EndCycle(CPlayerObj* pPlayer)
{
	CTronPlayerObj* pTron = dynamic_cast<CTronPlayerObj*>(pPlayer);
	if (pTron) pTron->GetLightCyclePlayer().EndMultiplayer();
}

// Retail 0x100558e0 (victim, killer, both): the score of a crash in a race.
void CLightCycleMPRules::OnCycleCrash(CPlayerObj* pVictim, CPlayerObj* pKiller, bool bBoth)
{
	if (m_eState != kState_Racing) return;
	int nVictim = FindRacer(pVictim);
	if (nVictim < 0 || (m_aRacers[nVictim].bDerezzed && !bBoth)) return;
	int nKiller = FindRacer(pKiller);

	m_aRacers[nVictim].bDerezzed = true;
	// Retail 0x10055945: in a collision of two cycles, the killer is derezzed too and scores nothing.
	if (bBoth && nKiller >= 0)
		m_aRacers[nKiller].bDerezzed = true;
	else if (bBoth)
		g_pLTServer->CPrint("LightCycleMP: the other cycle of the collision with client %u is not a racer.", m_aRacers[nVictim].nClientId);
	UpdateScores(pVictim);
	if (bBoth && nKiller >= 0) UpdateScores(pKiller);
	bool bGameOver = false;

	// The owner of the trail scores the kill (+0x60), and its team too.
	if (!bBoth && nKiller >= 0 && nKiller != nVictim && !m_aRacers[nKiller].bDerezzed)
	{
		Racer& killer = m_aRacers[nKiller];
		ClientInfo& info = GetClient(killer.nClientId);
		killer.nKills++;
		killer.nRaceScore = (int16)(killer.nRaceScore + m_Options.nKillPointValue);
		info.nKills++;
		info.nScore = (int16)(info.nScore + m_Options.nKillPointValue);
		int nTeam = info.nTeam;
		if (nTeam >= 0 && nTeam < m_nNumTeams)
		{
			m_aTeams[nTeam].nScore = (int16)(m_aTeams[nTeam].nScore + m_Options.nKillPointValue);
			SendTeamUpdate(nTeam, LTNULL);
			CheckPoints(nTeam, bGameOver);
		}
		UpdateScores(killer.pPlayer);
	}

	// A cycle that hits its own trail loses SelfKillPointValue (+0x64), if it does not race alone.
	if (nKiller == nVictim && m_nNumRacers > 1)
	{
		Racer& victim = m_aRacers[nVictim];
		ClientInfo& info = GetClient(victim.nClientId);
		victim.nSelfKills++;
		victim.nRaceScore = (int16)(victim.nRaceScore - m_Options.nSelfKillPointValue);
		info.nSelfKills++;
		info.nScore = (int16)(info.nScore - m_Options.nSelfKillPointValue);
		int nTeam = info.nTeam;
		if (nTeam >= 0 && nTeam < m_nNumTeams)
		{
			m_aTeams[nTeam].nScore = (int16)(m_aTeams[nTeam].nScore - m_Options.nSelfKillPointValue);
			SendTeamUpdate(nTeam, LTNULL);
		}
		UpdateScores(victim.pPlayer);
	}
	g_pLTServer->CPrint("LightCycleMP: client %u derezzed by %s.", m_aRacers[nVictim].nClientId,
		bBoth ? "a collision with another cycle; both cycles derez" : (nKiller < 0 ? "a wall" : (nKiller == nVictim ? "its own trail" : "a trail of another racer")));

	// The riders and the teams that still ride.
	m_nRacersAlive = 0;
	int nLastAlive = -1;
	int nEliminatedTeam = kNoTeam;
	int nVictimTeam = GetClient(m_aRacers[nVictim].nClientId).nTeam;
	bool bVictimTeamAlive = false;
	for (int i = 0; i < kMaxRacers; i++)
	{
		if (!m_aRacers[i].pPlayer || m_aRacers[i].bDerezzed) continue;
		m_nRacersAlive++;
		nLastAlive = i;
		if (GetClient(m_aRacers[i].nClientId).nTeam == nVictimTeam) bVictimTeamAlive = true;
	}
	if (nVictimTeam >= 0 && nVictimTeam < m_nNumTeams && !bVictimTeamAlive)
	{
		m_aTeams[nVictimTeam].bEliminated = true;
		nEliminatedTeam = nVictimTeam;
	}
	int nTeamsAlive = 0;
	int nAliveTeam = kNoTeam;
	for (int i = 0; i < kMaxRacers; i++)
	{
		if (!m_aRacers[i].pPlayer || m_aRacers[i].bDerezzed) continue;
		int nTeam = GetClient(m_aRacers[i].nClientId).nTeam;
		if (nTeam == nAliveTeam) continue;
		bool bCounted = false;
		for (int j = 0; j < i; j++)
		{
			if (m_aRacers[j].pPlayer && !m_aRacers[j].bDerezzed && GetClient(m_aRacers[j].nClientId).nTeam == nTeam) bCounted = true;
		}
		if (!bCounted) nTeamsAlive++;
		nAliveTeam = nTeam;
	}

	// The last rider wins the race (+0x68), if one rider is left.
	if (m_nRacersAlive <= 1 && nLastAlive >= 0)
	{
		Racer& winner = m_aRacers[nLastAlive];
		ClientInfo& info = GetClient(winner.nClientId);
		winner.nRaceScore = (int16)(winner.nRaceScore + m_Options.nWinRacePointValue);
		info.nScore = (int16)(info.nScore + m_Options.nWinRacePointValue);
		info.nRaceWins++;
		int nTeam = info.nTeam;
		if (nTeam >= 0 && nTeam < m_nNumTeams)
		{
			m_aTeams[nTeam].nScore = (int16)(m_aTeams[nTeam].nScore + m_Options.nWinRacePointValue);
			m_aTeams[nTeam].nRaceWins++;
			SendTeamUpdate(nTeam, LTNULL);
			CheckPoints(nTeam, bGameOver);
		}
		UpdateScores(winner.pPlayer);
		nAliveTeam = nTeam;
	}

	if (bGameOver)
	{
		EndGame(1);
		return;
	}
	if (m_nRacersAlive > 1 && nTeamsAlive > 1)
	{
		if (nEliminatedTeam != kNoTeam)
		{
			CAutoMessage cMsg;
			StartMessage(cMsg, kLCMP_TeamEliminated);
			cMsg.Writeuint32((uint32)nEliminatedTeam);
			g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
		}
		return;
	}

	// One team left: with more than one rider left, that team wins the race (+0x68 once).
	int nWinnerTeam = m_nRacersAlive ? nAliveTeam : kNoTeam;
	if (m_nRacersAlive > 1 && nWinnerTeam >= 0 && nWinnerTeam < m_nNumTeams)
	{
		m_aTeams[nWinnerTeam].nRaceWins++;
		m_aTeams[nWinnerTeam].nScore = (int16)(m_aTeams[nWinnerTeam].nScore + m_Options.nWinRacePointValue);
		SendTeamUpdate(nWinnerTeam, LTNULL);
	}
	EndRace(nWinnerTeam);
}

// Retail 0x10055a6d..0x10055b89: at TotalPoints the game ends. Near the limit, sub id 0x27 tells the teams.
void CLightCycleMPRules::CheckPoints(int nTeam, bool& bGameOver)
{
	if (!m_Options.nTotalPoints) return;
	int nScore = m_aTeams[nTeam].nScore;
	if (nScore >= (int)m_Options.nTotalPoints)
	{
		bGameOver = true;
		return;
	}
	int nLeft = (int)m_Options.nTotalPoints - nScore;
	if (nLeft > LTMAX((int)m_Options.nKillPointValue, (int)m_Options.nWinRacePointValue)) return;
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_NearWin);
	cMsg.Writeuint8((uint8)nTeam);
	cMsg.Writeuint16((uint16)nLeft);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

// Retail 0x10055fe0: the race ends, the scores show for 10 s.
void CLightCycleMPRules::EndRace(int nWinnerTeam)
{
	m_eState = kState_RaceOver;
	m_lstSkipClients.clear();
	m_fStateWait = kRaceOverTime;
	m_fStateStart = GetNow();
	m_nRaceWinner = nWinnerTeam;
	m_nTiedTeams = 0;
	SendRaceResult();
	g_pLTServer->CPrint("LightCycleMP: race %d ends, winner team %d, %d riders left.", (int)m_nRace, nWinnerTeam, (int)m_nRacersAlive);
}

// Retail 0x10057700 (reason 0 races, 1 points, 2 time): the team with the most points wins.
void CLightCycleMPRules::EndGame(uint8 nReason)
{
	m_nRaceWinner = kNoTeam;
	m_nTiedTeams = 0;
	m_nRacersAlive = 0;
	int nBest = -0x8000;
	for (int i = 0; i < m_nNumTeams; i++)
	{
		bool bMembers = false;
		for (uint32 j = 0; j < m_lstClients.size(); j++)
		{
			if (m_lstClients[j].nTeam == i) bMembers = true;
		}
		if (!bMembers) continue;
		if (m_aTeams[i].nScore > nBest)
		{
			nBest = m_aTeams[i].nScore;
			m_nRaceWinner = i;
			m_nTiedTeams = 0;
		}
		else if (m_aTeams[i].nScore == nBest)
		{
			m_nTiedTeams++;
		}
	}
	m_eState = kState_GameOver;
	m_lstSkipClients.clear();
	m_fStateWait = kGameOverTime;
	m_fStateStart = GetNow();
	m_nEndReason = nReason;
	SendGameResult();
	m_nRace = 1;
	g_pLTServer->CPrint("LightCycleMP: the game ends (reason %d), winner team %d with %d points, %d tied teams.",
		(int)nReason, m_nRaceWinner, nBest, (int)m_nTiedTeams);
}

// Retail 0x10055263..0x100552db: the scores start again for a new game on the same world.
void CLightCycleMPRules::ResetScores()
{
	for (uint32 i = 0; i < m_lstClients.size(); i++)
	{
		ClientInfo& info = m_lstClients[i];
		info.nScore = 0;
		info.nKills = 0;
		info.nSelfKills = 0;
		info.nRaceWins = 0;
	}
	for (int i = 0; i < kSpectatorTeam; i++)
	{
		m_aTeams[i].nScore = 0;
		m_aTeams[i].nRaceWins = 0;
		m_aTeams[i].bEliminated = false;
		SendTeamUpdate(i, LTNULL);
	}
	for (int i = 0; i < kMaxRacers; i++)
	{
		if (m_aRacers[i].pPlayer) UpdateScores(m_aRacers[i].pPlayer);
	}
	m_nRace = 1;
	m_bGameTimeStarted = false;
}

void CLightCycleMPRules::RestartGame()
{
	ResetScores();
	SetupRace();
}

// Retail 0x10054df0.
void CLightCycleMPRules::Update()
{
	float fNow = GetNow();
	bool bWaitDone = fNow - m_fStateStart >= m_fStateWait;
	switch (m_eState)
	{
		case kState_Countdown:
			if (bWaitDone || m_nNumRacers >= kMaxRacers)
			{
				if (m_nNumRacers) StartRace();
				else m_eState = kState_Idle;
			}
			break;

		case kState_Racing:
			if (m_Options.nTotalTime > 0 && m_bGameTimeStarted)
			{
				float fLeft = (float)m_Options.nTotalTime * 60.0f - GetElapsedGameTime();
				if (fLeft <= 0.0f)
				{
					EndGame(2);
					break;
				}
				// Sub id 0x25 at 30, 15 and 5 s before the end (CRES 3490).
				if (m_nWarning && (int)fLeft < (int)m_nWarning)
				{
					CAutoMessage cMsg;
					StartMessage(cMsg, kLCMP_TimeWarning);
					cMsg.Writeuint8(m_nWarning);
					g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
					m_nWarning = (m_nWarning == 30) ? 15 : (m_nWarning == 15 ? 5 : 0);
				}
			}
			break;

		case kState_RaceOver:
			if (!bWaitDone) break;
			if (m_Options.nTotalRaces && m_nRace >= m_Options.nTotalRaces)
			{
				EndGame(0);
				break;
			}
			m_nRace++;
			if (m_Options.nTotalRaces && m_nRace == m_Options.nTotalRaces)
			{
				// Sub id 0x26: the last race, with the leading team and the number of teams tied with it.
				int nLead = kNoTeam;
				int nBest = -0x8000;
				uint8 nTied = 0;
				for (int i = 0; i < m_nNumTeams; i++)
				{
					bool bMembers = false;
					for (uint32 j = 0; j < m_lstClients.size(); j++)
					{
						if (m_lstClients[j].nTeam == i) bMembers = true;
					}
					if (!bMembers) continue;
					if (m_aTeams[i].nScore > nBest) { nBest = m_aTeams[i].nScore; nLead = i; nTied = 0; }
					else if (m_aTeams[i].nScore == nBest) nTied++;
				}
				CAutoMessage cMsg;
				StartMessage(cMsg, kLCMP_LastRace);
				cMsg.Writeuint8((uint8)nLead);
				cMsg.Writeuint8(nTied);
				g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
			}
			SetupRace();
			break;

		case kState_GameOver:
			if (!bWaitDone) break;
			// Retail 0x1005522f..0x10055256: with more than one map, the next world; else a new game on this world.
			if (m_nNumMaps > 1 && g_pServerMissionMgr)
			{
				m_eState = kState_Idle;
				g_pLTServer->CPrint("LightCycleMP: the next world.");
				g_pServerMissionMgr->NextRound();
				break;
			}
			RestartGame();
			break;

		default:
			break;
	}

	// Retail 0x10055324..0x10055570: the ping check of the team members (0x100579a0). The port skips the check if
	// MaxPing is 0, as Disc Arena does.
	if (!m_Options.nMaxPing || fNow - m_fLastPingCheck <= kPingCheckTime) return;
	m_fLastPingCheck = fNow;
	for (uint32 i = 0; i < m_lstClients.size(); i++)
	{
		ClientInfo& info = m_lstClients[i];
		HCLIENT hClient = GetClientOf(info.nClientId);
		if (!hClient || !HasTeam(info.nClientId)) continue;
		float fPing = 0.0f;
		g_pLTServer->GetClientPing(hClient, fPing);
		uint32 nPing = (uint32)LTMAX(0.0f, fPing + 0.5f);
		if (nPing <= m_Options.nMaxPing)
		{
			if (info.nPingStrikes) info.nPingStrikes--;
			continue;
		}
		info.nPingStrikes++;
		if (info.nPingStrikes <= kMaxPingStrikes) continue;
		info.nPingStrikes = 0;
		CAutoMessage cMsg;
		StartMessage(cMsg, kLCMP_PingTooHigh);
		cMsg.Writeuint16((uint16)LTMIN(nPing, 0xffffu));
		cMsg.Writeuint16(m_Options.nMaxPing);
		g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
		g_pLTServer->CPrint("LightCycleMP: client %u has a ping of %u ms (max %u). The client watches now.", info.nClientId, nPing, (uint32)m_Options.nMaxPing);
		ChangeTeam(info.nClientId, kSpectatorTeam);
	}
}

// The start point of a racer: a free point of the game type MultiplayerLightcycles. Retail 0x100d7300 shuffles
// the points of the game type and takes the first point that no racer holds (start point +0x5c).
GameStartPoint* CLightCycleMPRules::TakeStartPoint(CPlayerObj* pPlayer)
{
	if (FindRacer(pPlayer) < 0) return LTNULL;
	GameStartPoint::StartPointList lstPoints;
	const GameStartPoint::StartPointList& lstAll = GameStartPoint::GetStartPointList();
	for (uint32 i = 0; i < lstAll.size(); i++)
	{
		GameStartPoint* pPoint = lstAll[i];
		if (pPoint->IsLocked() || stricmp(pPoint->GetGameType().c_str(), "MultiplayerLightcycles") != 0) continue;
		if (std::find(m_lstTakenPoints.begin(), m_lstTakenPoints.end(), pPoint) != m_lstTakenPoints.end()) continue;
		lstPoints.push_back(pPoint);
	}
	if (lstPoints.empty())
	{
		g_pLTServer->CPrint("LightCycleMP: no free start point of the game type MultiplayerLightcycles.");
		return LTNULL;
	}
	for (int i = 1; i < (int)lstPoints.size(); ++i)
		std::swap(lstPoints[i], lstPoints[GetRandom(0, i)]);
	m_lstTakenPoints.push_back(lstPoints[0]);
	return lstPoints[0];
}

// Retail 0x100d5c83..0x100d5cb5 and 0x10076a8c..0x10076c17: a new player starts at the primary SpectatorObject, with its rotation.
void CLightCycleMPRules::MoveToSpectatorPoint(CPlayerObj* pPlayer) const
{
	if (!pPlayer || !pPlayer->GetClient()) return;
	SpectatorObject* pPoint = SpectatorObject::GetDefault();
	if (!pPoint)
	{
		g_pLTServer->CPrint("LightCycleMP: the world has no SpectatorObject. The new player stays where it is.");
		return;
	}
	LTVector vPos;
	g_pLTServer->GetObjectPos(pPoint->m_hObject, &vPos);
	g_pLTServer->SetObjectPos(pPlayer->m_hObject, &vPos);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_PLAYER_ORIENTATION);
	cMsg.Writeuint8(MID_ORIENTATION_ALL);
	cMsg.WriteLTVector(pPoint->GetRotationEuler());
	g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

// The players carry the scores of the port scoreboard: the score is the game score, the frags the points of this
// race, the tags the race wins.
void CLightCycleMPRules::UpdateScores(CPlayerObj* pPlayer) const
{
	if (!pPlayer) return;
	const ClientInfo* pInfo = FindClient(GetClientIdOf(pPlayer));
	if (!pInfo) return;
	CPlayerScore* pScore = pPlayer->GetPlayerScore();
	if (!pScore) return;
	int nSlot = FindRacer(pPlayer);
	int nRaceScore = nSlot >= 0 ? m_aRacers[nSlot].nRaceScore : 0;
	pScore->SetValues(pInfo->nScore, nRaceScore, pInfo->nRaceWins);
	pScore->UpdateClients();
	SendRecord(pInfo->nClientId, LTNULL);
}

// Retail 0x10132b30: message 122 with the light cycle scores of a player.
void CLightCycleMPRules::SendRecord(uint32 nClientId, HCLIENT hClient) const
{
	const ClientInfo* pInfo = FindClient(nClientId);
	if (!pInfo) return;
	TronCycleRecord record;
	record.nClientId = nClientId;
	record.nScore = pInfo->nScore;
	record.nKills = (int16)pInfo->nKills;
	record.nSelfKills = (int16)pInfo->nSelfKills;
	record.nRaceWins = (int16)pInfo->nRaceWins;
	for (int i = 0; i < kMaxRacers; i++)
	{
		const Racer& racer = m_aRacers[i];
		if (!racer.pPlayer || racer.nClientId != nClientId) continue;
		record.nRaceScore = racer.nRaceScore;
		record.nRaceKills = (int16)racer.nKills;
		record.nRaceSelfKills = (int16)racer.nSelfKills;
		record.bDerezzed = racer.bDerezzed;
	}
	CAutoMessage cMsg;
	record.WriteUpdate(cMsg);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x100573c3 and 0x100573d3: a client that comes in gets the speed and the trail length. It moves its own cycle.
void CLightCycleMPRules::SendGameSettings(HCLIENT hClient) const
{
	const CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_GAME_SETTINGS);
	cMsg.Writefloat(pButes->GetSpeedScalar());
	cMsg.Writefloat(pButes->GetMaxTrailLength(NULL));
	cMsg.Writeuint8(0);
	cMsg.Writeuint8(0);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x100566d0, sub id 0x16: the racers and the seconds before the race.
void CLightCycleMPRules::SendState(HCLIENT hClient) const
{
	uint16 nSeconds = 0;
	if (m_eState == kState_Countdown)
	{
		float fLeft = m_fStateWait - (GetNow() - m_fStateStart);
		nSeconds = (uint16)LTMAX(0.0f, fLeft + 0.5f);
	}
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_State);
	cMsg.Writeuint8(m_nNumRacers);
	cMsg.Writeuint16(nSeconds);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x10056910, sub id 0x18.
void CLightCycleMPRules::SendRaceResult() const
{
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_RaceResult);
	cMsg.Writeuint16((uint16)kRaceOverTime);
	cMsg.Writeuint8(m_nRace);
	cMsg.Writeuint8((uint8)m_nRaceWinner);
	cMsg.Writeuint8(m_nRacersAlive);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

// Retail 0x10056b30, sub id 0x19.
void CLightCycleMPRules::SendGameResult() const
{
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_GameResult);
	cMsg.Writeuint16((uint16)kGameOverTime);
	cMsg.Writeuint8(m_nEndReason);
	cMsg.Writeuint8((uint8)m_nRaceWinner);
	cMsg.Writeuint8(m_nTiedTeams);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

// Retail 0x100573ab sends the team table (0x101335f0) to a client that comes in, then the 17 team updates
// (message 122). The port also sends sub id 0x51 for each client: the DA and LC clients read the members from it.
void CLightCycleMPRules::SendTeams(HCLIENT hClient) const
{
	CAutoMessage cTable;
	StartMessage(cTable, kLCMP_TeamTable);
	cTable.Writeuint8((uint8)m_nNumTeams);
	cTable.Writeuint8(m_Options.nMaxTeamSize);
	g_pLTServer->SendToClient(cTable.Read(), hClient, MESSAGE_GUARANTEED);
	for (int t = 0; t <= kSpectatorTeam; t++)
		SendTeamUpdate(t, hClient);

	for (uint32 i = 0; i < m_lstClients.size(); i++)
	{
		CAutoMessage cMsg;
		StartMessage(cMsg, kLCMP_TeamChange);
		cMsg.Writeuint32(m_lstClients[i].nClientId);
		cMsg.Writeuint8((uint8)m_lstClients[i].nTeam);
		g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
	}
}

// Retail 0x101330c0: message 122. The LC rules send it after a change of the points (+0x12, 0x10132f60) or of
// the race wins (+0x0c, 0x10132f40): 0x10055a94, 0x10055c85, 0x10055d74.
void CLightCycleMPRules::SendTeamUpdate(int nTeam, HCLIENT hClient) const
{
	if (nTeam < 0 || nTeam > kSpectatorTeam)
		return;
	TronTeamRecord team;
	team.nId = (uint8)nTeam;
	team.nState = 1;
	if (nTeam < kSpectatorTeam)
	{
		team.nScore = m_aTeams[nTeam].nRaceWins;
		team.nPoints = m_aTeams[nTeam].nScore;
		team.nMaxMembers = m_Options.nMaxTeamSize;
	}
	for (uint32 i = 0; i < m_lstClients.size(); i++)
		if (m_lstClients[i].nTeam == nTeam)
			team.lstMembers.push_back(m_lstClients[i].nClientId);
	CAutoMessage cMsg;
	team.WriteUpdate(cMsg);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail sub id 0x21 (bit): the client watches (1) or races (0).
void CLightCycleMPRules::SendSpectator(CPlayerObj* pPlayer, bool bOn) const
{
	if (!pPlayer || !pPlayer->GetClient()) return;
	CAutoMessage cMsg;
	StartMessage(cMsg, kLCMP_Spectator);
	cMsg.Writebool(bOn);
	g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

void CLightCycleMPRules::WriteState(char* szBuf, uint32 nBufLen) const
{
	static const char* const s_aszStates[] = { "idle", "countdown", "racing", "raceover", "gameover" };
	int nLen = snprintf(szBuf, nBufLen, "state %s race %d racers %d alive %d winner %d teams %d",
		s_aszStates[m_eState], (int)m_nRace, (int)m_nNumRacers, (int)m_nRacersAlive, m_nRaceWinner, m_nNumTeams);
	for (uint32 i = 0; i < m_lstClients.size() && nLen > 0 && (uint32)nLen < nBufLen; i++)
	{
		const ClientInfo& info = m_lstClients[i];
		const char* szRole = info.bSpectator ? "watch" : (info.bWaiting ? "wait" : "race");
		nLen += snprintf(szBuf + nLen, nBufLen - nLen, "; client %u team %d %s score %d kills %d self %d wins %d",
			info.nClientId, info.nTeam, szRole, (int)info.nScore, (int)info.nKills, (int)info.nSelfKills, (int)info.nRaceWins);
	}
}
