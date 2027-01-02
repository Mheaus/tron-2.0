// ----------------------------------------------------------------------- //
//
// MODULE  : DiscArenaRules.cpp
//
// PURPOSE : The rules of the retail Disc Arena and Disc Tournament games.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "DiscArenaRules.h"
#include "ClientMsgGate.h"
#include "Arena.h"
#include "ArenaStartPoint.h"
#include "GameServerShell.h"
#include "MPRulesHelpers.h"
#include "MsgIDs.h"
#include "TronTeamRecord.h"
#include "PlayerObj.h"
#include "TronPlayerObj.h"
#include "ServerMissionMgr.h"
#include "CVarTrack.h"
#include <algorithm>

extern CVarTrack g_vtNetFriendlyFire;

CDiscArenaRules* CDiscArenaRules::s_pInstance = LTNULL;

namespace
{
	// Retail message 200 and its sub ids (server writers in OBJECT.LTO, client reader CSHELL 0x1000da80).
	enum
	{
		kSubSettings = 0x00,
		kSubMatchInfo = 0x01,
		kSubMatchResult = 0x02,
		kSubPointBegin = 0x03,
		kSubPointResult = 0x04,
		kSubGameResult = 0x05,
		kSubPointCountdown = 0x06,
		kSubGameCountdown = 0x07,
		kSubGameInfo = 0x08,
		kSubNotice = 0x09,
		kSubBye = 0x0a,
		kSubFrozen = 0x0b,
		kSubTeamTable = 0x50,
		kSubTeamChange = 0x51,
		kSubPingTooHigh = 0x53,
		kSubMapChange = 0x65,
	};

	const float kTimeWarnings[3] = { 30.0f, 15.0f, 5.0f };	// 0x10285c20
	const int kMaxPingStrikes = 10;
	const float kPingCheckPeriod = 0.5f;					// 0x10285c1c
	const float kMapChangeDelay = 10.0f;					// 0x10285c18
	const float kNextGameExtraDelay = 5.0f;				// 0x10285c14
	const float kLoserHold = 5.0f;						// 0x102843f0
	const float kFirstPointDelay = 5.0f;					// 0x10285c04
	const float kFirstFinalPointDelay = 7.0f;				// 0x10285c08
	const float kBetweenPointsDelay = 3.0f;				// 0x10285c10
	const float kMatchOverDelay = 4.0f;					// 0x10285c0c
	const int kNeverPlayedHere = 1000;

	float Now() { return g_pLTServer->GetTime(); }

	// 0 to less than 1. The largest value of rand() is 32767 on Windows only.
	float RandomUnit() { return (float)((double)rand() / ((double)RAND_MAX + 1.0)); }
}

CDiscArenaRules::CDiscArenaRules()
{
	s_pInstance = this;
	m_eGameType = eGameTypeDiscArena;
	m_fMatchTimeLimit = 0.0f;
	m_fTimeLimit = 0.0f;
	m_fPreGameDelay = 0.0f;
	m_nNumMaps = 1;
	m_bBuilt = false;
	m_bGameRunning = false;
	m_bMapChangePending = false;
	m_bMapChangeNoticePending = false;
	m_fNextEventTime = -1.0f;
	m_fNextCountdownTick = 0.0f;
	m_nGamesOnMap = 0;
	m_fLastPingCheck = 0.0f;
	m_fGameEndTime = -1.0f;
	m_fNextTimeWarning = -1.0f;
	m_nTimeWarning = 0;
	m_nNumTeams = 0;
	m_bQueueOpen = false;
	m_nBracketSkip = 0;
	m_bBracketFinished = false;
	for (int i = 0; i < kNumArenas; i++)
	{
		m_aArenas[i].nIndex = i;
		m_aArenas[i].pArena = LTNULL;
	}
	ClearArenas();
}

CDiscArenaRules::~CDiscArenaRules()
{
	OnLevelEnd();
	if (s_pInstance == this)
		s_pInstance = LTNULL;
}

// Retail 0x100478d0. The team count is MaxPlayers / MaxTeamSize (CTeamMgr 0x10133340).
bool CDiscArenaRules::Init(GameType eGameType, const DiscArenaGameOptions& options, uint32 nNumMaps)
{
	if (eGameType != eGameTypeDiscArena && eGameType != eGameTypeDiscTournament)
		return false;
	m_eGameType = eGameType;
	m_Options = options;
	if (m_Options.nMaxTeamSize < 1)
	{
		g_pLTServer->CPrint("DiscArena: MaxTeamSize 0 is not valid. The team size is 1.");
		m_Options.nMaxTeamSize = 1;
	}
	m_fMatchTimeLimit = (float)m_Options.nMatchTimeLimit * 60.0f;
	m_fTimeLimit = (eGameType == eGameTypeDiscArena) ? (float)m_Options.nTimeLimit * 60.0f : 0.0f;
	m_fPreGameDelay = (float)m_Options.nPreGameDelay;
	m_nNumMaps = nNumMaps;
	m_nNumTeams = LTMIN((int)(m_Options.nMaxPlayers / m_Options.nMaxTeamSize), (int)kSpectatorTeam);
	g_pLTServer->CPrint("DiscArena: %s, %d teams of %d, %d points per match, match time %d s, pre-game delay %d s, %d maps.",
		GameTypeToString(eGameType), m_nNumTeams, (int)m_Options.nMaxTeamSize, (int)m_Options.nPointsPerMatch,
		(int)m_fMatchTimeLimit, (int)m_fPreGameDelay, (int)m_nNumMaps);
	return true;
}

// Retail 0x10047b80 (shell slot 8): the pre-game countdown starts, the scores reset, the four arenas are read.
void CDiscArenaRules::OnLevelStart()
{
	OnLevelEnd();
	m_bMapChangePending = false;
	m_bMapChangeNoticePending = false;
	m_nGamesOnMap = 0;
	m_fGameEndTime = -1.0f;
	m_fNextTimeWarning = -1.0f;
	m_nTimeWarning = 0;
	m_fLastPingCheck = 0.0f;
	m_bGameRunning = false;
	m_fNextEventTime = Now() + m_fPreGameDelay;
	m_fNextCountdownTick = NextCountdownTick(m_fNextEventTime, 1.0f, m_fNextCountdownTick);
	for (int i = 0; i <= kSpectatorTeam; i++)
	{
		m_aTeams[i].nWins = 0;
		m_aTeams[i].nLosses = 0;
		m_aTeams[i].nState = 1;
		m_aTeams[i].fTimer = 0.0f;
		m_aTeams[i].lstArenaAge.clear();
	}
	// Retail 0x100478d0 sets NetFriendlyFire. The port sets it at each world start, after the mission manager.
	if (!g_vtNetFriendlyFire.IsInitted())
		g_vtNetFriendlyFire.Init(g_pLTServer, "NetFriendlyFire", LTNULL, 0.0f);
	g_vtNetFriendlyFire.SetFloat(m_Options.bFriendlyFire ? 1.0f : 0.0f);
	BuildArenas();
	m_bBuilt = true;
}

void CDiscArenaRules::OnLevelEnd()
{
	for (std::list<Match*>::iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); ++it)
		delete *it;
	m_lstMatches.clear();
	m_lstPendingSpawns.clear();
	m_mapStartPoints.clear();
	QueueClear();
	BracketReset();
	ClearArenas();
	m_bBuilt = false;
}

// ----------------------------------------------------------------------- //
// Players and teams
// ----------------------------------------------------------------------- //

CPlayerObj* CDiscArenaRules::GetPlayer(uint32 nClientId) const
{
	HCLIENT hClient = g_pLTServer->GetClientHandle(nClientId);
	return hClient ? (CPlayerObj*)g_pLTServer->GetClientUserData(hClient) : LTNULL;
}

uint32 CDiscArenaRules::GetClientId(CPlayerObj* pPlayer) const
{
	return (pPlayer && pPlayer->GetClient()) ? g_pLTServer->GetClientID(pPlayer->GetClient()) : (uint32)-1;
}

CDiscArenaRules::PlayerInfo& CDiscArenaRules::GetInfo(uint32 nClientId)
{
	std::map<uint32, PlayerInfo>::iterator it = m_mapPlayers.find(nClientId);
	if (it == m_mapPlayers.end())
	{
		PlayerInfo info;
		info.nTeam = kNoTeam;
		info.eState = kPlayerOut;
		info.nGameWins = 0;
		info.nPingStrikes = 0;
		it = m_mapPlayers.insert(std::make_pair(nClientId, info)).first;
	}
	return it->second;
}

void CDiscArenaRules::SetPlayerState(uint32 nClientId, int eState)
{
	PlayerInfo& info = GetInfo(nClientId);
	if (info.eState == eState)
		return;
	info.eState = eState;
	SendPlayerUpdate(nClientId, LTNULL);
}

void CDiscArenaRules::SetDerezzes(uint32 nClientId, int nDerezzes)
{
	CPlayerObj* pPlayer = GetPlayer(nClientId);
	if (!pPlayer)
		return;
	CPlayerScore* pScore = pPlayer->GetPlayerScore();
	pScore->SetValues(pScore->GetScore(), nDerezzes, pScore->GetTags());
	pScore->UpdateClients();
	SendPlayerUpdate(nClientId, LTNULL);
}

// Retail 0x100df091..0x100df140: +1 for the killer, or -1 if the victim is a team mate, and only if both players are in
// play. A suicide and a death without a killer change nothing.
void CDiscArenaRules::ScoreKill(CPlayerObj* pVictim)
{
	CPlayerObj* pKiller = dynamic_cast<CPlayerObj*>(g_pLTServer->HandleToObject(pVictim->GetDestructible()->GetLastDamager()));
	if (!pKiller || pKiller == pVictim)
		return;
	const uint32 nKiller = GetClientId(pKiller);
	if (GetPlayerState(nKiller) != kPlayerInPlay || GetPlayerState(GetClientId(pVictim)) != kPlayerInPlay)
		return;
	SetDerezzes(nKiller, pKiller->GetPlayerScore()->GetFrags() + (AreTeamMates(pKiller, pVictim) ? -1 : 1));
}

bool CDiscArenaRules::AreTeamMates(CPlayerObj* pA, CPlayerObj* pB) const
{
	if (!pA || !pB || pA == pB)
		return false;
	const int nTeam = GetTeamOfClient(GetClientId(pA));
	return nTeam >= 0 && nTeam < kSpectatorTeam && nTeam == GetTeamOfClient(GetClientId(pB));
}

int CDiscArenaRules::GetTeamOfClient(uint32 nClientId) const
{
	std::map<uint32, PlayerInfo>::const_iterator it = m_mapPlayers.find(nClientId);
	return it == m_mapPlayers.end() ? kNoTeam : it->second.nTeam;
}

int CDiscArenaRules::GetPlayerState(uint32 nClientId) const
{
	std::map<uint32, PlayerInfo>::const_iterator it = m_mapPlayers.find(nClientId);
	return it == m_mapPlayers.end() ? kPlayerOut : it->second.eState;
}

int CDiscArenaRules::GetGameWins(uint32 nClientId) const
{
	auto it = m_mapPlayers.find(nClientId);
	return it != m_mapPlayers.end() ? it->second.nGameWins : 0;
}

int CDiscArenaRules::GetArenaOfClient(uint32 nClientId) const
{
	const int nTeam = GetTeamOfClient(nClientId);
	for (std::list<Match*>::const_iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); ++it)
	{
		if (nTeam >= 0 && ((*it)->nTeam[0] == nTeam || (*it)->nTeam[1] == nTeam))
			return (*it)->pArena ? (*it)->pArena->nIndex : -1;
	}
	return -1;
}

int CDiscArenaRules::CountTeamsWithPlayers() const
{
	int nCount = 0;
	for (int i = 0; i < m_nNumTeams; i++)
	{
		if (!m_aTeams[i].lstClients.empty())
			nCount++;
	}
	return nCount;
}

void CDiscArenaRules::RemoveFromTeam(uint32 nClientId)
{
	PlayerInfo& info = GetInfo(nClientId);
	if (info.nTeam < 0)
		return;
	std::vector<uint32>& lst = m_aTeams[info.nTeam].lstClients;
	lst.erase(std::remove(lst.begin(), lst.end(), nClientId), lst.end());
	info.nTeam = kNoTeam;
}

// Retail 0x1004ab70.
bool CDiscArenaRules::CheckPing(CPlayerObj* pPlayer, uint16& nPing) const
{
	nPing = 0;
	if (!pPlayer || !m_Options.nMaxPing || !pPlayer->GetClient())
		return true;
	float fPing = 0.0f;
	g_pLTServer->GetClientPing(pPlayer->GetClient(), fPing);
	if (fPing < 0.0f)
		fPing = 0.0f;
	nPing = (uint16)(fPing + 0.5f);
	return nPing <= m_Options.nMaxPing;
}

// Retail 0x10049aa0. A full team sends the player to the spectators (CTeamMgr 0x10133530).
void CDiscArenaRules::ChangeTeam(uint32 nClientId, int nTeam)
{
	if (nTeam != kSpectatorTeam && (nTeam < 0 || nTeam >= m_nNumTeams))
		return;
	PlayerInfo& info = GetInfo(nClientId);
	const int nOldTeam = info.nTeam;
	if (nOldTeam == nTeam)
		return;
	CPlayerObj* pPlayer = GetPlayer(nClientId);
	if (!pPlayer)
		return;

	info.nPingStrikes = 0;
	RemovePlayerFromMatches(pPlayer);
	LeaveTeam(pPlayer->GetClient());
	PlaceSpectator(pPlayer, -1);

	if (nTeam != kSpectatorTeam && m_aTeams[nTeam].lstClients.size() >= m_Options.nMaxTeamSize)
		nTeam = kSpectatorTeam;
	m_aTeams[nTeam].lstClients.push_back(nClientId);
	info.nTeam = nTeam;
	info.eState = (m_eGameType == eGameTypeDiscArena && m_bGameRunning && nTeam != kSpectatorTeam) ? kPlayerWaiting : kPlayerOut;
	SetDerezzes(nClientId, 0);

	// Only Disc Arena lets a new team join a running game: it goes to the end of the queue.
	if (m_bGameRunning && m_eGameType == eGameTypeDiscArena && nTeam != kSpectatorTeam && m_aTeams[nTeam].lstClients.size() == 1)
	{
		QueuePush(nTeam);
		m_aTeams[nTeam].nState = 0;
	}

	// Retail 0x10049d1f..0x10049d45: a member of a team of two or more wears the team colour.
	const bool bTeamColor = m_Options.nMaxTeamSize > 1 && nTeam < kSpectatorTeam;
	pPlayer->SetModelColor(bTeamColor ? nTeam : pPlayer->GetOwnModelColor());

	if (nOldTeam != nTeam)
	{
		CAutoMessage cMsg;
		WriteHeader(cMsg, kSubTeamChange);
		cMsg.Writeuint32(nClientId);
		cMsg.Writeuint8((uint8)nTeam);
		SendToAll(cMsg.Read());
		g_pLTServer->CPrint("DiscArena: %s joins team %d.", pPlayer->GetNetUniqueName(), nTeam);
		SendTeamUpdate(nOldTeam, LTNULL);
		SendTeamUpdate(nTeam, LTNULL);
	}
}

// ----------------------------------------------------------------------- //
// Arenas and start points
// ----------------------------------------------------------------------- //

void CDiscArenaRules::ClearArenas()
{
	for (int i = 0; i < kNumArenas; i++)
	{
		ArenaInfo& arena = m_aArenas[i];
		arena.bBusy = false;
		arena.nSpectatorIndex = 0;
		arena.nTeamIndex = 0;
		arena.pArena = LTNULL;
		arena.lstSpectatorPoints.clear();
		arena.lstTeamPoints[0].clear();
		arena.lstTeamPoints[1].clear();
	}
}

// Retail 0x1004bd30. The world Arena and ArenaStartPoint numbers are 1..4; retail stores them minus one.
void CDiscArenaRules::BuildArenas()
{
	ClearArenas();
	for (int i = 0; i < kNumArenas; i++)
	{
		ArenaInfo& arena = m_aArenas[i];
		arena.pArena = Arena::FindArena((uint8)(i + 1));
		const GameStartPoint::StartPointList& lstPoints = GameStartPoint::GetStartPointList();
		for (GameStartPoint::StartPointList::const_iterator it = lstPoints.begin(); it != lstPoints.end(); ++it)
		{
			ArenaStartPoint* pPoint = dynamic_cast<ArenaStartPoint*>(*it);
			if (!pPoint || pPoint->GetArena() != i + 1)
				continue;
			switch (pPoint->GetSide())
			{
				case ArenaStartPoint::kSideTeam1: arena.lstTeamPoints[0].push_back(pPoint); break;
				case ArenaStartPoint::kSideTeam2: arena.lstTeamPoints[1].push_back(pPoint); break;
				default: arena.lstSpectatorPoints.push_back(pPoint); break;
			}
		}
		const uint32 nSpec = (uint32)arena.lstSpectatorPoints.size();
		const uint32 nPairs = (uint32)LTMIN(arena.lstTeamPoints[0].size(), arena.lstTeamPoints[1].size());
		arena.nSpectatorIndex = LTMIN((uint32)(RandomUnit() * nSpec), nSpec - 1);
		arena.nTeamIndex = LTMIN((uint32)(RandomUnit() * nPairs), nPairs - 1);
		g_pLTServer->CPrint("DiscArena: arena %d: %s, %d spectator points, %d Team 1 points, %d Team 2 points.", i + 1,
			arena.pArena ? "Arena object" : "no Arena object", (int)nSpec, (int)arena.lstTeamPoints[0].size(), (int)arena.lstTeamPoints[1].size());
	}
}

int CDiscArenaRules::CountFreeArenas() const
{
	int nCount = 0;
	for (int i = 0; i < kNumArenas; i++)
	{
		if (!m_aArenas[i].bBusy)
			nCount++;
	}
	return nCount;
}

// Retail 0x1004a390: the free arena where the two teams, on average, did not play for the longest time.
// A random number breaks the ties.
CDiscArenaRules::ArenaInfo* CDiscArenaRules::AllocArena(int nTeamA, int nTeamB)
{
	std::vector<int>& lstA = m_aTeams[nTeamA].lstArenaAge;
	std::vector<int>& lstB = m_aTeams[nTeamB].lstArenaAge;
	lstA.resize(kNumArenas, kNeverPlayedHere);
	lstB.resize(kNumArenas, kNeverPlayedHere);

	struct Choice { float fKey; int nRandom; int nIndex; };
	std::vector<Choice> lstChoices;
	for (int i = 0; i < kNumArenas; i++)
	{
		Choice choice = { (float)(lstA[i] + lstB[i]) * 0.5f, LTMIN((int)(RandomUnit() * 1024.0f), 1023), i };
		lstChoices.push_back(choice);
	}
	std::stable_sort(lstChoices.begin(), lstChoices.end(), [](const Choice& a, const Choice& b)
		{ return a.fKey != b.fKey ? a.fKey > b.fKey : a.nRandom > b.nRandom; });

	for (size_t c = 0; c < lstChoices.size(); c++)
	{
		ArenaInfo& arena = m_aArenas[lstChoices[c].nIndex];
		if (arena.bBusy)
			continue;
		for (int j = 0; j < kNumArenas; j++)
		{
			if (j == arena.nIndex)
				lstA[j] = lstB[j] = 0;
			else
			{
				lstA[j]++;
				lstB[j]++;
			}
		}
		arena.bBusy = true;
		return &arena;
	}
	return LTNULL;
}

ArenaStartPoint* CDiscArenaRules::GetSpectatorStartPoint(ArenaInfo& arena, CPlayerObj* pPlayer)
{
	return PickRotatingStartPoint(arena.lstSpectatorPoints, arena.nSpectatorIndex, pPlayer);
}

ArenaStartPoint* CDiscArenaRules::GetTeamStartPoint(ArenaInfo& arena, int nSide, CPlayerObj* pPlayer)
{
	if (nSide < 0 || nSide > 1)
		return LTNULL;
	return PickRotatingStartPoint(arena.lstTeamPoints[nSide], arena.nTeamIndex, pPlayer);
}

// Retail 0x1004c2c0: the command runs with the Arena world object as its sender.
void CDiscArenaRules::SendArenaCommand(ArenaInfo& arena, int nEvent)
{
	if (arena.pArena)
		arena.pArena->SendEventCommand((Arena::Event)nEvent);
}

// The port respawns the player through CPlayerObj::Respawn; CGameServerShell::FindStartPoint asks
// TakeStartPoint for the point. Retail calls the player respawn (vtable +0x198) with the point.
void CDiscArenaRules::RespawnAt(CPlayerObj* pPlayer, ArenaStartPoint* pPoint)
{
	if (!pPlayer || !pPlayer->GetClient())
		return;
	if (!pPoint)
	{
		g_pLTServer->CPrint("DiscArena: no start point for %s. The player respawns at a free start point.", pPlayer->GetNetUniqueName());
		return;
	}
	CTronPlayerObj* pTronPlayer = dynamic_cast<CTronPlayerObj*>(pPlayer);
	if (pTronPlayer)
		pTronPlayer->RecallArenaDiscs();
	m_mapStartPoints[GetClientId(pPlayer)] = pPoint;
	pPlayer->Respawn();
	pPlayer->ResetAfterDeath();
	if (pTronPlayer && pPoint->GetSide() == ArenaStartPoint::kSideSpectator && !m_Options.bDiscsInSpectator)
		pTronPlayer->RemoveArenaWeapons();
}

GameStartPoint* CDiscArenaRules::TakeStartPoint(CPlayerObj* pPlayer)
{
	if (!pPlayer)
		return LTNULL;
	std::map<uint32, GameStartPoint*>::iterator it = m_mapStartPoints.find(GetClientId(pPlayer));
	if (it != m_mapStartPoints.end())
	{
		GameStartPoint* pPoint = it->second;
		m_mapStartPoints.erase(it);
		return pPoint;
	}
	// The first spawn of a new player: retail queues a spectator spawn (0x10049440). The engine spawns the
	// player at once, so it goes to a spectator point of a random arena now.
	if (!m_bBuilt)
		return LTNULL;
	const int nFirst = LTMIN((int)(RandomUnit() * kNumArenas), kNumArenas - 1);
	for (int k = 0; k < kNumArenas; k++)
	{
		ArenaInfo& arena = m_aArenas[(nFirst + k) % kNumArenas];
		if (!arena.lstSpectatorPoints.empty())
			return GetSpectatorStartPoint(arena, pPlayer);
	}
	return LTNULL;
}

// Retail 0x1004a9c0. An arena -1 queues the player for SpawnPendingPlayers.
void CDiscArenaRules::PlaceSpectator(CPlayerObj* pPlayer, int nArena)
{
	if (!pPlayer)
		return;
	const uint32 nClientId = GetClientId(pPlayer);
	if (nArena < 0)
	{
		if (std::find(m_lstPendingSpawns.begin(), m_lstPendingSpawns.end(), nClientId) == m_lstPendingSpawns.end())
			m_lstPendingSpawns.push_back(nClientId);
		return;
	}
	RespawnAt(pPlayer, GetSpectatorStartPoint(m_aArenas[nArena], pPlayer));
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubFrozen);
	cMsg.Writebool(false);
	g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

void CDiscArenaRules::PlaceTeamAsSpectators(int nTeam, int nArena)
{
	if (nTeam < 0)
		return;
	const std::vector<uint32> lstClients = m_aTeams[nTeam].lstClients;
	for (size_t i = 0; i < lstClients.size(); i++)
		PlaceSpectator(GetPlayer(lstClients[i]), nArena);
}

// Retail 0x1004a910: each waiting player goes to the spectator points of a random arena that has a match.
void CDiscArenaRules::SpawnPendingPlayers()
{
	std::list<uint32> lstPending;
	lstPending.swap(m_lstPendingSpawns);
	for (std::list<uint32>::iterator it = lstPending.begin(); it != lstPending.end(); ++it)
	{
		const int nFirst = LTMIN((int)(RandomUnit() * kNumArenas), kNumArenas - 1);
		int nArena = 0;
		for (int k = 0; k < kNumArenas; k++)
		{
			if (m_aArenas[(nFirst + k) % kNumArenas].bBusy)
			{
				nArena = (nFirst + k) % kNumArenas;
				break;
			}
		}
		PlaceSpectator(GetPlayer(*it), nArena);
	}
}

// Retail 0x1004a870.
void CDiscArenaRules::RemoveTeamFromPending(int nTeam)
{
	if (nTeam < 0)
		return;
	const std::vector<uint32>& lstClients = m_aTeams[nTeam].lstClients;
	for (size_t i = 0; i < lstClients.size(); i++)
		m_lstPendingSpawns.remove(lstClients[i]);
}

// ----------------------------------------------------------------------- //
// Matches (retail CArenaMatch, 0x60 bytes, code 0x1004abf0..0x1004bd23)
// ----------------------------------------------------------------------- //

bool CDiscArenaRules::IsOnTeam(int nTeam, CPlayerObj* pPlayer) const
{
	return nTeam >= 0 && GetTeamOfClient(GetClientId(pPlayer)) == nTeam;
}

CDiscArenaRules::Match* CDiscArenaRules::FindMatchOfPlayer(CPlayerObj* pPlayer)
{
	for (std::list<Match*>::iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); ++it)
	{
		if (IsOnTeam((*it)->nTeam[0], pPlayer) || IsOnTeam((*it)->nTeam[1], pPlayer))
			return *it;
	}
	return LTNULL;
}

// Retail 0x1004afb0 and 0x1004b000. The first point has a 7 s countdown in the final of a tournament, else 5 s.
CDiscArenaRules::Match* CDiscArenaRules::StartMatch(int nTeamA, int nTeamB, ArenaInfo* pArena, bool bLongCountdown, int nRound, int nRounds, const BracketPair* pPair)
{
	Match* pMatch = debug_new(Match);
	memset(pMatch, 0, sizeof(Match));
	pMatch->nWinner = -1;
	pMatch->nBracketSlot[0] = pPair ? pPair->nSlotA : -1;
	pMatch->nBracketSlot[1] = pPair ? pPair->nSlotB : -1;
	pMatch->nBracketPair = pPair ? pPair->nIndex : -1;
	pMatch->nRound = nRound;
	pMatch->nRounds = nRounds;
	m_lstMatches.push_back(pMatch);

	for (int nSide = 0; nSide < 2; nSide++)
	{
		const std::vector<uint32>& lstClients = m_aTeams[nSide ? nTeamB : nTeamA].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			if (GetPlayerState(lstClients[i]) == kPlayerWaiting)
				SetPlayerState(lstClients[i], kPlayerInMatch);
		}
	}
	pMatch->pArena = pArena;
	pMatch->fTimeLimit = m_fMatchTimeLimit;
	pMatch->fEndTime = Now() + m_fMatchTimeLimit;
	pMatch->nNumPoints = m_Options.nPointsPerMatch;
	pMatch->nPointsToWin = (m_Options.nPointsPerMatch + 1) / 2;
	pMatch->nTeam[0] = nTeamA;
	pMatch->nTeam[1] = nTeamB;
	g_pLTServer->CPrint("DiscArena: match team %d against team %d in arena %d, best of %d, %d s.", nTeamA, nTeamB,
		pArena->nIndex + 1, pMatch->nNumPoints, (int)m_fMatchTimeLimit);
	SendArenaCommand(*pArena, Arena::kEventMatchStart);
	StartPoint(*pMatch, bLongCountdown ? kFirstFinalPointDelay : kFirstPointDelay);
	SendMatchInfo(*pMatch, false, false, LTNULL);
	return pMatch;
}

// Retail 0x1004b220: the alive players stop, then each player of the match respawns at a team start point
// (side 0 at the "Team 1" points, side 1 at the "Team 2" points).
void CDiscArenaRules::StartPoint(Match& match, float fDelay)
{
	match.eState = Match::kCountdown;
	match.fPointStart = Now() + fDelay;
	match.fLastTick = NextCountdownTick(match.fPointStart, 1.0f, 0.0f);
	match.nDeaths[0] = match.nDeaths[1] = 0;
	for (int nSide = 0; nSide < 2; nSide++)
	{
		if (match.nTeam[nSide] < 0)
			continue;
		const std::vector<uint32> lstClients = m_aTeams[match.nTeam[nSide]].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			const uint32 nClientId = lstClients[i];
			if (GetPlayerState(nClientId) == kPlayerInPlay)
				SetPlayerState(nClientId, kPlayerInMatch);
			if (GetPlayerState(nClientId) != kPlayerInMatch)
				continue;
			CPlayerObj* pPlayer = GetPlayer(nClientId);
			if (!pPlayer)
				continue;
			CAutoMessage cMsg;
			WriteHeader(cMsg, kSubFrozen);
			cMsg.Writebool(true);
			g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
			RespawnAt(pPlayer, GetTeamStartPoint(*match.pArena, nSide, pPlayer));
			SendArenaCommand(*match.pArena, Arena::kEventPlayerSpawn);
		}
	}
}

// Retail 0x1004ac20.
void CDiscArenaRules::UpdateMatch(Match& match)
{
	const float fNow = Now();
	if ((match.eState == Match::kCountdown || match.eState == Match::kInPlay) && fNow > match.fEndTime)
	{
		OnMatchTimeLimit(match);
		return;
	}
	switch (match.eState)
	{
		case Match::kCountdown:
			if (fNow > match.fPointStart)
			{
				for (int nSide = 0; nSide < 2; nSide++)
				{
					if (match.nTeam[nSide] < 0)
						continue;
					const std::vector<uint32>& lstClients = m_aTeams[match.nTeam[nSide]].lstClients;
					for (size_t i = 0; i < lstClients.size(); i++)
					{
						if (GetPlayerState(lstClients[i]) == kPlayerInMatch)
							SetPlayerState(lstClients[i], kPlayerInPlay);
					}
				}
				match.eState = Match::kInPlay;
				SendArenaCommand(*match.pArena, Arena::kEventPointStart);
				g_pLTServer->CPrint("DiscArena: arena %d: the point starts (%d - %d).", match.pArena->nIndex + 1, match.nScore[0], match.nScore[1]);
				CAutoMessage cMsg;
				WriteHeader(cMsg, kSubPointBegin);
				CLTMsgRef_Read cRead = cMsg.Read();
				SendToTeam(cRead, match.nTeam[0], true);
				SendToTeam(cRead, match.nTeam[1], true);
			}
			else if (fNow > match.fLastTick)
			{
				const uint16 nSeconds = (uint16)(match.fPointStart - fNow + 0.1f);
				if (nSeconds >= 1 && nSeconds <= 5)
				{
					CAutoMessage cMsg;
					WriteHeader(cMsg, kSubPointCountdown);
					cMsg.Writeuint16(nSeconds);
					CLTMsgRef_Read cRead = cMsg.Read();
					SendToTeam(cRead, match.nTeam[0], true);
					SendToTeam(cRead, match.nTeam[1], true);
				}
				match.fLastTick = NextCountdownTick(match.fPointStart, 1.0f, match.fLastTick);
			}
			break;

		case Match::kBetweenPoints:
			if (fNow > match.fNextPoint)
				StartPoint(match, kFirstPointDelay);
			break;

		case Match::kOver:
			if (fNow > match.fOverUntil)
				match.eState = Match::kFinished;
			break;

		default:
			break;
	}
}

// Retail 0x1004b430. The match ends when a side has (PointsPerMatch + 1) / 2 points.
void CDiscArenaRules::EndPoint(Match& match, int nWinnerSide)
{
	SendArenaCommand(*match.pArena, Arena::kEventPointEnd);
	for (int nSide = 0; nSide < 2; nSide++)
	{
		if (match.nTeam[nSide] < 0)
			continue;
		const std::vector<uint32>& lstClients = m_aTeams[match.nTeam[nSide]].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			CTronPlayerObj* pTronPlayer = dynamic_cast<CTronPlayerObj*>(GetPlayer(lstClients[i]));
			if (pTronPlayer && GetPlayerState(lstClients[i]) == kPlayerInPlay)
				pTronPlayer->RecallArenaDiscs();
		}
	}

	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubPointResult);
	cMsg.Writeuint8((uint8)match.nTeam[0]);
	cMsg.Writeuint8((uint8)match.nScore[0]);
	cMsg.Writeuint8((uint8)match.nScore[1]);
	cMsg.Writebool(nWinnerSide >= 0);
	cMsg.Writeuint8((uint8)(nWinnerSide >= 0 ? match.nTeam[nWinnerSide] : match.nTeam[0]));
	SendToAll(cMsg.Read());
	g_pLTServer->CPrint("DiscArena: arena %d: point to side %d, score %d - %d.", match.pArena->nIndex + 1, nWinnerSide, match.nScore[0], match.nScore[1]);

	if (LTMAX(match.nScore[0], match.nScore[1]) < match.nPointsToWin && match.eState != Match::kOver)
	{
		match.eState = Match::kBetweenPoints;
		match.fNextPoint = Now() + kBetweenPointsDelay;
		return;
	}

	match.eState = (match.eState == Match::kOver) ? Match::kFinished : Match::kOver;
	match.fOverUntil = Now() + kMatchOverDelay;
	DecideWinner(match);
	CAutoMessage cResult;
	WriteHeader(cResult, kSubMatchResult);
	cResult.Writeuint8((uint8)match.nTeam[GetWinnerSide(match)]);
	SendToAll(cResult.Read());
	g_pLTServer->CPrint("DiscArena: arena %d: team %d wins the match %d - %d.", match.pArena->nIndex + 1,
		match.nTeam[GetWinnerSide(match)], match.nScore[0], match.nScore[1]);
}

// Retail 0x1004b210.
void CDiscArenaRules::OnMatchTimeLimit(Match& match)
{
	g_pLTServer->CPrint("DiscArena: arena %d: the match time is over.", match.pArena ? match.pArena->nIndex + 1 : 0);
	match.eState = Match::kOver;
	EndPoint(match, -1);
}

// Retail 0x1004bbb0. On a tie, the side with less damage wins: 100 minus the hit points of each player in
// play, plus 100 for each death of the last point. A full tie goes to side 0.
void CDiscArenaRules::DecideWinner(Match& match)
{
	if (match.nScore[0] < match.nScore[1])
		match.nWinner = 1;
	else if (match.nScore[0] > match.nScore[1])
		match.nWinner = 0;
	else
	{
		float fLoss[2] = { 0.0f, 0.0f };
		for (int nSide = 0; nSide < 2; nSide++)
		{
			if (match.nTeam[nSide] >= 0)
			{
				const std::vector<uint32>& lstClients = m_aTeams[match.nTeam[nSide]].lstClients;
				for (size_t i = 0; i < lstClients.size(); i++)
				{
					CPlayerObj* pPlayer = GetPlayer(lstClients[i]);
					if (pPlayer && GetPlayerState(lstClients[i]) == kPlayerInPlay)
						fLoss[nSide] += 100.0f - pPlayer->GetDestructible()->GetHitPoints();
				}
			}
			fLoss[nSide] += (float)match.nDeaths[nSide] * 100.0f;
		}
		match.nWinner = (fLoss[0] > fLoss[1]) ? 1 : 0;
	}
}

// Retail 0x1004b860: when the last player in play of a side dies, the other side takes the point.
void CDiscArenaRules::OnMatchPlayerDeath(Match& match, CPlayerObj* pPlayer)
{
	const uint32 nClientId = GetClientId(pPlayer);
	if (GetPlayerState(nClientId) != kPlayerInPlay)
		return;
	int nSide;
	if (IsOnTeam(match.nTeam[0], pPlayer))
		nSide = 0;
	else if (IsOnTeam(match.nTeam[1], pPlayer))
		nSide = 1;
	else
		return;
	const int nOther = 1 - nSide;

	SendArenaCommand(*match.pArena, Arena::kEventPlayerDeath);
	match.nDeaths[nSide]++;
	bool bLastAlive = true;
	const std::vector<uint32>& lstClients = m_aTeams[match.nTeam[nSide]].lstClients;
	for (size_t i = 0; i < lstClients.size(); i++)
	{
		if (lstClients[i] != nClientId && GetPlayerState(lstClients[i]) == kPlayerInPlay)
		{
			bLastAlive = false;
			break;
		}
	}
	SetPlayerState(nClientId, kPlayerInMatch);
	if (bLastAlive)
	{
		match.nScore[nOther]++;
		EndPoint(match, nOther);
	}
}

// Retail 0x1004b720: the last player of a side leaves, the other side wins. Returns the bracket slot of the side.
int CDiscArenaRules::OnMatchPlayerLeave(Match& match, CPlayerObj* pPlayer)
{
	int nSide;
	if (IsOnTeam(match.nTeam[0], pPlayer))
		nSide = 0;
	else if (IsOnTeam(match.nTeam[1], pPlayer))
		nSide = 1;
	else
		return -1;
	const uint32 nClientId = GetClientId(pPlayer);
	const int eState = GetPlayerState(nClientId);
	if (eState != kPlayerInPlay && eState != kPlayerInMatch)
		return -1;

	int nInMatch = 0;
	const std::vector<uint32>& lstClients = m_aTeams[match.nTeam[nSide]].lstClients;
	for (size_t i = 0; i < lstClients.size(); i++)
	{
		const int eOther = GetPlayerState(lstClients[i]);
		if (eOther == kPlayerInPlay || eOther == kPlayerInMatch)
			nInMatch++;
	}
	if (nInMatch > 1)
	{
		if (eState == kPlayerInPlay)
			OnMatchPlayerDeath(match, pPlayer);
		return -1;
	}
	if (match.eState != Match::kOver && match.eState != Match::kFinished)
	{
		const int nOther = 1 - nSide;
		match.nScore[nOther] = match.nPointsToWin;
		EndPoint(match, nOther);
	}
	match.nTeam[nSide] = kNoTeam;
	return (m_eGameType == eGameTypeDiscTournament) ? match.nBracketSlot[nSide] : -1;
}

// Retail 0x1004b120: the arena is free again; the players wait for a match, or are out of the tournament.
void CDiscArenaRules::StopMatch(Match& match)
{
	if (match.pArena)
	{
		SendArenaCommand(*match.pArena, Arena::kEventMatchEnd);
		match.pArena->bBusy = false;
	}
	for (int nSide = 0; nSide < 2; nSide++)
	{
		const int nTeam = match.nTeam[nSide];
		if (nTeam < 0)
			continue;
		const std::vector<uint32>& lstClients = m_aTeams[nTeam].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			const int eState = GetPlayerState(lstClients[i]);
			if (eState == kPlayerInPlay || eState == kPlayerInMatch)
				SetPlayerState(lstClients[i], (m_eGameType != eGameTypeDiscArena && m_aTeams[nTeam].nState == 2) ? kPlayerOut : kPlayerWaiting);
		}
	}
	match.pArena = LTNULL;
	match.nTeam[0] = match.nTeam[1] = kNoTeam;
	match.eState = Match::kIdle;
}

void CDiscArenaRules::RemovePlayerFromMatches(CPlayerObj* pPlayer)
{
	const uint32 nClientId = GetClientId(pPlayer);
	m_lstPendingSpawns.remove(nClientId);
	m_mapStartPoints.erase(nClientId);
	for (std::list<Match*>::iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); ++it)
	{
		const int nSlot = OnMatchPlayerLeave(**it, pPlayer);
		if (nSlot >= 0)
			BracketClearSlot(nSlot);
	}
}

// ----------------------------------------------------------------------- //
// Events from the server shell
// ----------------------------------------------------------------------- //

// Retail 0x10049440: the new player waits for a spectator spawn and gets the state of the game.
void CDiscArenaRules::OnPlayerAdded(CPlayerObj* pPlayer)
{
	if (!pPlayer || !pPlayer->GetClient())
		return;
	const uint32 nClientId = GetClientId(pPlayer);
	PlayerInfo& info = GetInfo(nClientId);
	info.eState = kPlayerOut;
	info.nPingStrikes = 0;
	// Retail shell slot 29 (0x100571e0) puts each new client on the spectator team.
	if (info.nTeam < 0)
	{
		info.nTeam = kSpectatorTeam;
		m_aTeams[kSpectatorTeam].lstClients.push_back(nClientId);
	}
	g_pLTServer->CPrint("DiscArena: %s (client %d) joins as a spectator.", pPlayer->GetNetUniqueName(), (int)nClientId);

	// Retail 0x10068260: no loadout at a spectator point, if the option is off. The engine spawned the player before the rules.
	CTronPlayerObj* pTronPlayer = dynamic_cast<CTronPlayerObj*>(pPlayer);
	if (pTronPlayer && !m_Options.bDiscsInSpectator)
		pTronPlayer->RemoveArenaWeapons();

	HCLIENT hClient = pPlayer->GetClient();
	SendSettings(hClient);
	SendTeamTable(hClient);
	SendPlayerUpdate(nClientId, LTNULL);
	for (std::map<uint32, PlayerInfo>::const_iterator it = m_mapPlayers.begin(); it != m_mapPlayers.end(); ++it)
	{
		if (it->first != nClientId)
			SendPlayerUpdate(it->first, hClient);
	}
	for (std::list<Match*>::iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); ++it)
		SendMatchInfo(**it, true, it == m_lstMatches.begin(), hClient);
	if (m_bMapChangePending)
		SendSubOnly(kSubMapChange, hClient);
}

// Retail 0x10049590 (shell slot 27).
void CDiscArenaRules::OnPlayerDeath(CPlayerObj* pPlayer)
{
	ScoreKill(pPlayer);
	std::list<Match*> lstMatches = m_lstMatches;
	for (std::list<Match*>::iterator it = lstMatches.begin(); it != lstMatches.end(); ++it)
		OnMatchPlayerDeath(**it, pPlayer);
}

// Retail 0x100495d0 (shell slot 28): a dead player of a match respawns at a spectator point of its arena.
void CDiscArenaRules::OnRespawnRequest(CPlayerObj* pPlayer)
{
	if (!pPlayer)
		return;
	Match* pMatch = FindMatchOfPlayer(pPlayer);
	PlaceSpectator(pPlayer, pMatch && pMatch->pArena ? pMatch->pArena->nIndex : -1);
}

// Retail 0x10049470 (shell slot 30). Disc Arena takes an empty team out of the queue.
void CDiscArenaRules::OnClientExit(HCLIENT hClient)
{
	if (!hClient)
		return;
	const uint32 nClientId = g_pLTServer->GetClientID(hClient);
	LeaveTeam(hClient);
	m_mapPlayers.erase(nClientId);
	m_mapStartPoints.erase(nClientId);
}

void CDiscArenaRules::LeaveTeam(HCLIENT hClient)
{
	const uint32 nClientId = g_pLTServer->GetClientID(hClient);
	const int nTeam = GetTeamOfClient(nClientId);
	if (nTeam < 0)
		return;
	CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hClient);
	if (pPlayer)
		RemovePlayerFromMatches(pPlayer);
	RemoveFromTeam(nClientId);
	if (m_eGameType == eGameTypeDiscArena && nTeam < kSpectatorTeam && m_aTeams[nTeam].lstClients.empty())
		QueueRemove(nTeam);
}

// Retail 0x100498d0 and 0x10049910: the client asks for a team (message 200, sub 0x51, u32 client id, u8 team).
bool CDiscArenaRules::OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	if (pMsg->PeekBits(8) != kSubTeamChange)
		return false;
	pMsg->ReadBits(8);
	const uint32 nClientId = pMsg->Readuint32();
	const int nTeam = pMsg->Readuint8();
	if (hSender && nClientId != g_pLTServer->GetClientID(hSender))
	{
		ClientMsgGate::LogRefusal(hSender, "a team for client %u", nClientId);
		return true;
	}
	CPlayerObj* pPlayer = GetPlayer(nClientId);
	if (!pPlayer)
		return true;
	uint16 nPing = 0;
	if (nTeam != kSpectatorTeam && !CheckPing(pPlayer, nPing))
	{
		CAutoMessage cMsg;
		WriteHeader(cMsg, kSubPingTooHigh);
		cMsg.Writeuint16(nPing);
		cMsg.Writeuint16(m_Options.nMaxPing);
		g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
		return true;
	}
	ChangeTeam(nClientId, nTeam);
	return true;
}

// ----------------------------------------------------------------------- //
// The game
// ----------------------------------------------------------------------- //

// Retail 0x10048030.
void CDiscArenaRules::ResetForNewGame()
{
	for (int t = 0; t < m_nNumTeams; t++)
	{
		Team& team = m_aTeams[t];
		team.nWins = 0;
		team.nLosses = 0;
		team.nState = 1;
		if (team.lstClients.empty())
			continue;
		team.nState = 0;
		for (size_t i = 0; i < team.lstClients.size(); i++)
		{
			PlayerInfo& info = GetInfo(team.lstClients[i]);
			info.nPingStrikes = 0;
			info.eState = kPlayerWaiting;
			SetDerezzes(team.lstClients[i], 0);
		}
	}
	for (int t = 0; t < m_nNumTeams; t++)
		SendTeamUpdate(t, LTNULL);
	SendGameInfo();
}

// Retail 0x10047eb0: the teams with players go into the queue in team order.
void CDiscArenaRules::StartArenaGame()
{
	m_bGameRunning = true;
	if (m_fTimeLimit > 0.0f)
	{
		m_fGameEndTime = Now() + m_fTimeLimit;
		m_fNextTimeWarning = m_fGameEndTime - kTimeWarnings[0];
		m_nTimeWarning = 0;
	}
	else
	{
		m_fGameEndTime = m_fNextTimeWarning = -1.0f;
		m_nTimeWarning = 3;
	}
	ResetForNewGame();
	QueueClear();
	for (int t = 0; t < m_nNumTeams; t++)
	{
		if (!m_aTeams[t].lstClients.empty())
			QueuePush(t);
	}
	g_pLTServer->CPrint("DiscArena: the game starts with %d teams.", CountTeamsWithPlayers());
	SendCountdown(0);
}

// Retail 0x10047d70.
void CDiscArenaRules::StartTournamentGame()
{
	m_bGameRunning = true;
	std::vector<int> lstTeams;
	for (int t = 0; t < m_nNumTeams; t++)
	{
		if (!m_aTeams[t].lstClients.empty())
			lstTeams.push_back(t);
	}
	BracketBuild(lstTeams);
	ResetForNewGame();
	g_pLTServer->CPrint("DiscArena: the tournament starts with %d teams, %d rounds.", (int)lstTeams.size(), BracketNumRounds());
	SendCountdown(0);
}

// Retail 0x10048240.
void CDiscArenaRules::EndGame()
{
	SendResults();
	m_fGameEndTime = m_fNextTimeWarning = -1.0f;
	m_bGameRunning = false;
	m_nTimeWarning = 0;
	if (++m_nGamesOnMap >= m_Options.nGamesPerMap && m_nNumMaps > 1)
	{
		m_bMapChangePending = m_bMapChangeNoticePending = true;
		m_fNextEventTime = Now() + kMapChangeDelay;
	}
	else
	{
		m_fNextEventTime = Now() + m_fPreGameDelay + kNextGameExtraDelay;
		m_fNextCountdownTick = NextCountdownTick(m_fNextEventTime, 1.0f, m_fNextCountdownTick) + kNextGameExtraDelay;
	}
	if (m_eGameType == eGameTypeDiscArena)
		QueueClear();
	else
		BracketReset();
	for (int t = 0; t <= kSpectatorTeam; t++)
	{
		const std::vector<uint32>& lstClients = m_aTeams[t].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
			SetPlayerState(lstClients[i], kPlayerOut);
	}
	g_pLTServer->CPrint("DiscArena: the game is over (%d of %d on this map).", m_nGamesOnMap, (int)m_Options.nGamesPerMap);
	SpawnPendingPlayers();
}

// Retail 0x10049260.
bool CDiscArenaRules::IsArenaGameOver() const
{
	if (m_fGameEndTime > 0.0f && Now() >= m_fGameEndTime)
		return true;
	for (int t = 0; t < m_nNumTeams; t++)
	{
		if (m_aTeams[t].nWins >= m_Options.nWinLimit)
			return true;
	}
	return false;
}

// Retail 0x100492e0: warnings at 30, 15 and 5 s before the end of the game.
void CDiscArenaRules::TimeWarnings()
{
	if (m_fNextTimeWarning == -1.0f || Now() < m_fNextTimeWarning)
		return;
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubNotice);
	cMsg.Writebool(false);
	cMsg.Writeuint8((uint8)kTimeWarnings[m_nTimeWarning]);
	SendToAll(cMsg.Read());
	m_nTimeWarning++;
	m_fNextTimeWarning = (m_nTimeWarning < 3) ? m_fGameEndTime - kTimeWarnings[m_nTimeWarning] : -1.0f;
}

// Retail 0x100483a0 (ping part): more than 10 checks over MaxPing, 0.5 s apart, send the player to the spectators.
void CDiscArenaRules::UpdatePings()
{
	if (!m_bGameRunning || !m_Options.nMaxPing || Now() < m_fLastPingCheck + kPingCheckPeriod)
		return;
	for (int t = 0; t < m_nNumTeams; t++)
	{
		const std::vector<uint32> lstClients = m_aTeams[t].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			CPlayerObj* pPlayer = GetPlayer(lstClients[i]);
			PlayerInfo& info = GetInfo(lstClients[i]);
			uint16 nPing = 0;
			if (!CheckPing(pPlayer, nPing))
			{
				if (++info.nPingStrikes > kMaxPingStrikes)
				{
					ChangeTeam(lstClients[i], kSpectatorTeam);
					CAutoMessage cMsg;
					WriteHeader(cMsg, kSubPingTooHigh);
					cMsg.Writeuint16(nPing);
					cMsg.Writeuint16(m_Options.nMaxPing);
					if (pPlayer)
						g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
				}
			}
			else if (info.nPingStrikes > 0)
				info.nPingStrikes--;
		}
	}
	m_fLastPingCheck = Now();
}

void CDiscArenaRules::UpdateCountdown(bool bTournament)
{
	if (bTournament && CountTeamsWithPlayers() < m_Options.nTeamsToStart)
	{
		m_fNextEventTime = Now() + m_fPreGameDelay;
		return;
	}
	if (Now() >= m_fNextEventTime)
	{
		if (bTournament)
			StartTournamentGame();
		else
			StartArenaGame();
	}
	else if (Now() >= m_fNextCountdownTick)
	{
		const uint16 nSeconds = (uint16)(m_fNextEventTime - Now() + 0.1f);
		if (nSeconds > 0)
			SendCountdown(nSeconds);
		m_fNextCountdownTick = NextCountdownTick(m_fNextEventTime, 1.0f, m_fNextCountdownTick);
	}
}

// Retail 0x100483a0 (shell slot 17).
void CDiscArenaRules::Update()
{
	if (!m_bBuilt)
		return;
	if (m_bMapChangePending)
	{
		if (m_fNextEventTime > 0.0f && Now() >= m_fNextEventTime)
		{
			// The change stays pending until the world goes away.
			m_fNextEventTime = -1.0f;
			g_pLTServer->CPrint("DiscArena: games per map reached, next map.");
			if (!g_pServerMissionMgr->NextRound())
				m_bMapChangePending = m_bMapChangeNoticePending = false;
			return;
		}
		if (m_bMapChangeNoticePending && Now() >= m_fNextEventTime - kMapChangeDelay * 0.5f)
		{
			SendSubOnly(kSubMapChange, LTNULL);
			m_bMapChangeNoticePending = false;
		}
		return;
	}
	UpdatePings();
	if (m_eGameType == eGameTypeDiscArena)
		UpdateArena();
	else
		UpdateTournament();
}

// Retail 0x10048dc0. Winner and loser both go back to the end of the queue; the next two teams play.
void CDiscArenaRules::UpdateArena()
{
	if (!m_bGameRunning)
	{
		UpdateCountdown(false);
		SpawnPendingPlayers();
		return;
	}

	const bool bOver = IsArenaGameOver();
	for (std::list<Match*>::iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); )
	{
		Match& match = **it;
		if (bOver)
		{
			if (match.eState != Match::kFinished)
				OnMatchTimeLimit(match);
		}
		else
			UpdateMatch(match);
		if (match.eState != Match::kFinished)
		{
			++it;
			continue;
		}
		const int nWinSide = GetWinnerSide(match);
		const int nWinner = match.nTeam[nWinSide];
		const int nLoser = match.nTeam[1 - nWinSide];
		if (!bOver)
		{
			if (nWinner >= 0)
			{
				m_aTeams[nWinner].nWins++;
				if (m_Options.nWinLimit - m_aTeams[nWinner].nWins == 1)
				{
					CAutoMessage cMsg;
					WriteHeader(cMsg, kSubNotice);
					cMsg.Writebool(true);
					cMsg.Writeuint8((uint8)nWinner);
					SendToAll(cMsg.Read());
				}
			}
			if (nLoser >= 0)
				m_aTeams[nLoser].nLosses++;
			SendTeamUpdate(nWinner, LTNULL);
			SendTeamUpdate(nLoser, LTNULL);
		}
		const int nTeamA = match.nTeam[0];
		const int nTeamB = match.nTeam[1];
		// Retail 0x100490aa..0x100490d1: the two teams go to the spectator points, if they do not play again at once.
		PlaceTeamAsSpectators(nTeamA, -1);
		PlaceTeamAsSpectators(nTeamB, -1);
		StopMatch(match);
		QueuePushPair(nTeamA, nTeamB);
		delete *it;
		it = m_lstMatches.erase(it);
	}
	if (bOver)
	{
		EndGame();
		return;
	}
	// Retail 0x10049156: after the deciding match no other match starts. The next update ends the game.
	if (IsArenaGameOver())
	{
		SpawnPendingPlayers();
		return;
	}
	TimeWarnings();
	while (CountFreeArenas() > 0)
	{
		int nTeamA, nTeamB;
		if (!QueuePopPair(nTeamA, nTeamB))
			break;
		RemoveTeamFromPending(nTeamA);
		RemoveTeamFromPending(nTeamB);
		ArenaInfo* pArena = AllocArena(nTeamA, nTeamB);
		if (!pArena)
			break;
		StartMatch(nTeamA, nTeamB, pArena, false, 0, -1, LTNULL);
	}
	SpawnPendingPlayers();
}

// Retail 0x10048750.
void CDiscArenaRules::UpdateTournament()
{
	for (int t = 0; t < m_nNumTeams; t++)
	{
		if (m_aTeams[t].nState == 2 && Now() >= m_aTeams[t].fTimer)
			m_aTeams[t].nState = 1;
	}
	if (!m_bGameRunning)
	{
		UpdateCountdown(true);
		SpawnPendingPlayers();
		return;
	}

	for (std::list<Match*>::iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); )
	{
		Match& match = **it;
		UpdateMatch(match);
		if (match.eState != Match::kFinished)
		{
			++it;
			continue;
		}
		const int nWinSide = GetWinnerSide(match);
		BracketPair pair = { match.nBracketSlot[0], match.nBracketSlot[1], match.nBracketPair, -2 };
		BracketReport(pair, match.nBracketSlot[nWinSide], true);
		const int nWinner = match.nTeam[nWinSide];
		const int nLoser = match.nTeam[1 - nWinSide];
		if (nWinner >= 0)
			m_aTeams[nWinner].nWins++;
		if (nLoser >= 0)
		{
			m_aTeams[nLoser].nLosses++;
			m_aTeams[nLoser].nState = 2;
			m_aTeams[nLoser].fTimer = Now() + kLoserHold;
		}
		SendTeamUpdate(nWinner, LTNULL);
		SendTeamUpdate(nLoser, LTNULL);
		StopMatch(match);
		PlaceTeamAsSpectators(nWinner, -1);
		PlaceTeamAsSpectators(nLoser, -1);
		delete *it;
		it = m_lstMatches.erase(it);
	}
	if (m_bBracketFinished)
	{
		EndGame();
		return;
	}
	// Retail 0x10048a74..0x10048cb2.
	BracketPair pair;
	while (CountFreeArenas() > 0 && BracketNextPair(pair))
	{
		if (pair.nSlotA == -1 || pair.nSlotB == -1)
		{
			NotifyBye(BracketTeam(pair.nSlotA == -1 ? pair.nSlotB : pair.nSlotA));
			continue;
		}
		const int nTeamA = BracketTeam(pair.nSlotA);
		const int nTeamB = BracketTeam(pair.nSlotB);
		const bool bEmptyA = nTeamA < 0 || m_aTeams[nTeamA].lstClients.empty();
		const bool bEmptyB = nTeamB < 0 || m_aTeams[nTeamB].lstClients.empty();
		if (bEmptyA && bEmptyB)
		{
			g_pLTServer->CPrint("DiscArena: bracket pair %d has no players on either side. Nobody goes to the next round.", pair.nIndex);
			// Retail drops the pair (0x10048bd1), and the tournament never ends.
			BracketReport(pair, -1, true);
			if (m_bBracketFinished)
			{
				EndGame();
				return;
			}
			continue;
		}
		if (bEmptyA || bEmptyB)
		{
			const int nSlot = bEmptyA ? pair.nSlotB : pair.nSlotA;
			NotifyBye(BracketTeam(nSlot));
			BracketReport(pair, nSlot, true);
			continue;
		}
		RemoveTeamFromPending(nTeamA);
		RemoveTeamFromPending(nTeamB);
		ArenaInfo* pArena = AllocArena(nTeamA, nTeamB);
		if (!pArena)
			break;
		const int nRounds = BracketNumRounds();
		int nRound = 0;
		for (int r = 0; r < 4; r++)
		{
			static const int kStart[4] = { 0, 8, 12, 14 };
			if (pair.nIndex >= kStart[r])
				nRound = r;
		}
		nRound += nRounds - 3;
		const bool bFinal = (nRound == nRounds);
		StartMatch(nTeamA, nTeamB, pArena, bFinal, nRound, nRounds, &pair);
		if (bFinal)
		{
			CAutoMessage cMsg;
			WriteHeader(cMsg, kSubNotice);
			cMsg.Writeuint8((uint8)nTeamA);
			cMsg.Writeuint8((uint8)nTeamB);
			cMsg.Writeuint8((uint8)pArena->nIndex);
			SendToAll(cMsg.Read());
		}
	}
	SpawnPendingPlayers();
}

// ----------------------------------------------------------------------- //
// The Disc Arena queue
// ----------------------------------------------------------------------- //

void CDiscArenaRules::QueueClear()
{
	m_lstQueue.clear();
	m_bQueueOpen = true;
}

void CDiscArenaRules::QueuePush(int nTeam)
{
	if (nTeam >= 0 && std::find(m_lstQueue.begin(), m_lstQueue.end(), nTeam) == m_lstQueue.end())
		m_lstQueue.push_back(nTeam);
}

// Retail 0x1001a130: the two teams of a finished match go to the back, side 0 first. If the queue was
// empty, only these two teams wait, and the flag stops their rematch while other teams still play.
void CDiscArenaRules::QueuePushPair(int nTeamA, int nTeamB)
{
	const bool bWasEmpty = m_lstQueue.empty();
	QueuePush(nTeamA);
	QueuePush(nTeamB);
	if (bWasEmpty && m_lstQueue.size() == 2)
		m_bQueueOpen = false;
}

void CDiscArenaRules::QueueRemove(int nTeam)
{
	m_lstQueue.remove(nTeam);
}

// Retail 0x10019f40. The first team taken goes to side 1 (nTeamB).
// - 2 teams queued: no rematch while more than 2 teams play, until the flag is set.
// - 3 teams queued: the front and the back.
// - 4 or more: the front and a random team of the others.
bool CDiscArenaRules::QueuePopPair(int& nTeamA, int& nTeamB)
{
	const size_t nQueued = m_lstQueue.size();
	if (nQueued < 2)
		return false;
	std::list<int>::iterator itA;
	if (nQueued == 2)
	{
		if (CountTeamsWithPlayers() > 2 && !m_bQueueOpen)
			return false;
		itA = std::next(m_lstQueue.begin());
	}
	else if (nQueued == 3)
		itA = std::prev(m_lstQueue.end());
	else
	{
		const int nRest = (int)nQueued - 1;
		int nIndex = LTMIN((int)(RandomUnit() * nRest), nRest - 1);
		if (!m_bQueueOpen && nIndex == 0)
			nIndex = 1;
		itA = std::next(m_lstQueue.begin(), 1 + nIndex);
	}
	m_bQueueOpen = true;
	nTeamB = m_lstQueue.front();
	nTeamA = *itA;
	m_lstQueue.erase(itA);
	m_lstQueue.pop_front();
	return true;
}

// ----------------------------------------------------------------------- //
// The Disc Tournament bracket
// ----------------------------------------------------------------------- //

namespace
{
	// Retail tables 0x10285f38 (pairs in each round) and 0x10285ef8 (bracket position of each seed).
	const int kRoundStart[4] = { 0, 8, 12, 14 };
	const int kRoundSize[4] = { 8, 4, 2, 1 };
	const int kSeedPosition[16] = { 0, 15, 8, 7, 5, 10, 13, 2, 3, 12, 11, 4, 6, 9, 14, 1 };

	int BracketRoundOf(int nPair)
	{
		for (int r = 0; r < 4; r++)
		{
			if (nPair >= kRoundStart[r] && nPair < kRoundStart[r] + kRoundSize[r])
				return r;
		}
		return 4;
	}

	int BracketNextIndex(int nPair)
	{
		const int r = BracketRoundOf(nPair);
		if (r >= 3)
			return -1;
		return kRoundStart[r + 1] + (nPair - kRoundStart[r]) / 2;
	}
}

// Retail 0x1005b340. Retail does not empty the ready queue. This has no effect: a tournament ends only after its
// last pair, and that pair leaves the queue before it plays.
void CDiscArenaRules::BracketReset()
{
	m_lstBracket.clear();
	m_lstBracketReady.clear();
	for (int i = 0; i < kNumBracketPairs; i++)
	{
		BracketPair& pair = m_aBracketPairs[i];
		pair.nSlotA = pair.nSlotB = pair.nWinner = -2;
		pair.nIndex = i;
	}
	m_nBracketSkip = 0;
	m_bBracketFinished = true;
}

// Retail 0x1005b5d0: a random seed for each team (rand), and byes for the seeds that have no team.
void CDiscArenaRules::BracketBuild(const std::vector<int>& lstTeams)
{
	BracketReset();
	m_lstBracket = lstTeams;
	m_bBracketFinished = false;
	const int nTeams = LTMIN((int)lstTeams.size(), 16);
	std::vector<int> lstSeeds;
	for (int i = 0; i < nTeams; i++)
		lstSeeds.push_back(i);
	for (int i = 0; i < nTeams; i++)
	{
		const int j = LTMIN((int)(RandomUnit() * nTeams), nTeams - 1);
		std::swap(lstSeeds[i], lstSeeds[j]);
	}
	for (int i = 0; i < nTeams; i++)
		BracketPlace(lstSeeds[i], kSeedPosition[i] / 2);
	for (int i = nTeams; i < 16; i++)
		BracketPlace(-1, kSeedPosition[i] / 2);
	BracketResolveByes(true);
}

// Retail 0x1005b980. A pair goes into the ready queue when its second slot is known, except for two byes.
void CDiscArenaRules::BracketPlace(int nSlot, int nPair)
{
	BracketPair& pair = m_aBracketPairs[nPair];
	if (pair.nSlotA == -2)
		pair.nSlotA = nSlot;
	else if (pair.nSlotB == -2)
	{
		pair.nSlotB = nSlot;
		if (pair.nSlotA != -1 || pair.nSlotB != -1)
			m_lstBracketReady.push_back(pair);
	}
}

// Retail 0x1005b890: a bye sends the other slot to the next round at once.
void CDiscArenaRules::BracketResolveByes(bool bInitial)
{
	for (int i = 0; i < kNumBracketPairs; i++)
	{
		const BracketPair pair = m_aBracketPairs[i];
		if (pair.nWinner != -2 || pair.nSlotA == -2 || pair.nSlotB == -2)
			continue;
		if (pair.nSlotA == -1)
			BracketReport(pair, pair.nSlotB, false);
		else if (pair.nSlotB == -1)
			BracketReport(pair, pair.nSlotA, false);
	}
	if (bInitial)
	{
		const int nRound = BracketRoundOf(BracketLeadingByes());
		for (int r = 0; r < nRound && r < 4; r++)
			m_nBracketSkip += kRoundSize[r];
	}
}

// Retail 0x1005b7e0. The tournament is finished when the final (pair 14) has a winner.
void CDiscArenaRules::BracketReport(const BracketPair& pair, int nWinnerSlot, bool bResolve)
{
	if (pair.nIndex < 0 || pair.nIndex >= kNumBracketPairs)
		return;
	m_aBracketPairs[pair.nIndex].nWinner = nWinnerSlot;
	const int nNext = BracketNextIndex(pair.nIndex);
	if (nNext >= 0)
		BracketPlace(nWinnerSlot, nNext);
	if (m_aBracketPairs[kNumBracketPairs - 1].nWinner != -2)
		m_bBracketFinished = true;
	if (bResolve)
		BracketResolveByes(false);
}

// Retail 0x1005b710: the pairs play in the order they become ready. A bye pair before the first round with
// a real match is dropped.
bool CDiscArenaRules::BracketNextPair(BracketPair& pair)
{
	while (!m_lstBracketReady.empty())
	{
		pair = m_lstBracketReady.front();
		m_lstBracketReady.pop_front();
		if (pair.nSlotA < 0 || pair.nSlotB < 0)
		{
			if (pair.nIndex < m_nBracketSkip)
				continue;
		}
		return true;
	}
	return false;
}

int CDiscArenaRules::BracketLeadingByes() const
{
	int k = 0;
	while (k < kNumBracketPairs && (m_aBracketPairs[k].nSlotA == -1 || m_aBracketPairs[k].nSlotB == -1))
		k++;
	return k;
}

// Retail 0x1005bad0: the rounds that have a real match (2 teams 1, 3..4 teams 2, 5..8 teams 3, 9..16 teams 4).
int CDiscArenaRules::BracketNumRounds() const
{
	return 4 - BracketRoundOf(BracketLeadingByes());
}

int CDiscArenaRules::BracketTeam(int nSlot) const
{
	return (nSlot >= 0 && nSlot < (int)m_lstBracket.size()) ? m_lstBracket[nSlot] : kNoTeam;
}

// Retail 0x1005b6f0 with the team -1: the slot loses its team.
void CDiscArenaRules::BracketClearSlot(int nSlot)
{
	if (nSlot >= 0 && nSlot < (int)m_lstBracket.size())
		m_lstBracket[nSlot] = kNoTeam;
}

// Retail 0x1004a1d0: one more win and message 0x0a. Only the players in a match get it.
void CDiscArenaRules::NotifyBye(int nTeam)
{
	if (nTeam < 0)
		return;
	m_aTeams[nTeam].nWins++;
	SendTeamUpdate(nTeam, LTNULL);
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubBye);
	SendToTeam(cMsg.Read(), nTeam, true);
	g_pLTServer->CPrint("DiscArena: team %d gets a bye.", nTeam);
}

// ----------------------------------------------------------------------- //
// Client messages
// ----------------------------------------------------------------------- //

void CDiscArenaRules::WriteHeader(ILTMessage_Write* pMsg, uint8 nSub) const
{
	pMsg->Writeuint8(MID_DISC_ARENA);
	pMsg->Writeuint8(nSub);
}

void CDiscArenaRules::SendToAll(ILTMessage_Read* pMsg) const
{
	g_pLTServer->SendToClient(pMsg, LTNULL, MESSAGE_GUARANTEED);
}

// Retail CTeamMgr 0x10133780. With bInMatchOnly, only the players in play or in a match get the message.
void CDiscArenaRules::SendToTeam(ILTMessage_Read* pMsg, int nTeam, bool bInMatchOnly) const
{
	if (nTeam < 0)
		return;
	const std::vector<uint32>& lstClients = m_aTeams[nTeam].lstClients;
	for (size_t i = 0; i < lstClients.size(); i++)
	{
		const int eState = GetPlayerState(lstClients[i]);
		if (bInMatchOnly && eState != kPlayerInPlay && eState != kPlayerInMatch)
			continue;
		HCLIENT hClient = g_pLTServer->GetClientHandle(lstClients[i]);
		if (hClient)
			g_pLTServer->SendToClient(pMsg, hClient, MESSAGE_GUARANTEED);
	}
}

void CDiscArenaRules::SendSubOnly(uint8 nSub, HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, nSub);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x10049740.
void CDiscArenaRules::SendSettings(HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubSettings);
	cMsg.Writeuint8(m_Options.nAirControl);
	if (m_eGameType == eGameTypeDiscArena)
	{
		cMsg.Writeuint8(m_Options.nWinLimit);
		cMsg.Writefloat(m_fGameEndTime > 0.0f ? m_fGameEndTime - Now() : -1.0f);
	}
	else
		cMsg.Writeuint8(m_bGameRunning ? (uint8)BracketNumRounds() : 0);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x1004964d sends the team table (0x101335f0) to a client that comes in. The 17 team updates (message 122)
// that follow it in retail are not ported: sub id 0x51 for each team member gives the members.
void CDiscArenaRules::SendTeamTable(HCLIENT hClient) const
{
	CAutoMessage cTable;
	WriteHeader(cTable, kSubTeamTable);
	cTable.Writeuint8((uint8)m_nNumTeams);
	cTable.Writeuint8(m_Options.nMaxTeamSize);
	g_pLTServer->SendToClient(cTable.Read(), hClient, MESSAGE_GUARANTEED);

	for (int t = 0; t <= kSpectatorTeam; t++)
	{
		SendTeamUpdate(t, hClient);
		const std::vector<uint32>& lstClients = m_aTeams[t].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			CAutoMessage cMsg;
			WriteHeader(cMsg, kSubTeamChange);
			cMsg.Writeuint32(lstClients[i]);
			cMsg.Writeuint8((uint8)t);
			g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
		}
	}
}

// Retail 0x101330c0: message 122 with the team record. The DA rules call it after a change of the wins, the
// losses or the members (0x10048928, 0x1004896d, 0x1004a211, 0x100480a0).
void CDiscArenaRules::SendTeamUpdate(int nTeam, HCLIENT hClient) const
{
	if (nTeam < 0 || nTeam > kSpectatorTeam)
		return;
	const Team& src = m_aTeams[nTeam];
	TronTeamRecord team;
	team.nId = (uint8)nTeam;
	team.nState = (uint8)src.nState;
	team.nScore = src.nWins;
	team.nLosses = src.nLosses;
	team.nMaxMembers = (nTeam == kSpectatorTeam) ? 0 : m_Options.nMaxTeamSize;
	team.lstMembers = src.lstClients;
	CAutoMessage cMsg;
	team.WriteUpdate(cMsg);
	if (hClient)
		g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
	else
		SendToAll(cMsg.Read());
}

// Retail 0x10132b30: message 122 with the player record.
void CDiscArenaRules::SendPlayerUpdate(uint32 nClientId, HCLIENT hClient) const
{
	std::map<uint32, PlayerInfo>::const_iterator it = m_mapPlayers.find(nClientId);
	CPlayerObj* pPlayer = GetPlayer(nClientId);
	if (it == m_mapPlayers.end() || !pPlayer)
		return;
	TronPlayerRecord player;
	player.nClientId = nClientId;
	player.nGameWins = it->second.nGameWins;
	player.nDerezzes = (int16)pPlayer->GetPlayerScore()->GetFrags();
	player.nState = (uint8)it->second.eState;
	CAutoMessage cMsg;
	player.WriteUpdate(cMsg);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x1004b980.
void CDiscArenaRules::SendMatchInfo(const Match& match, bool bQuiet, bool bClearList, HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubMatchInfo);
	cMsg.Writebool(bQuiet);
	cMsg.Writebool(bClearList);
	cMsg.Writeuint8((uint8)match.nTeam[0]);
	cMsg.Writeuint8((uint8)match.nTeam[1]);
	cMsg.Writeuint8((uint8)match.nScore[0]);
	cMsg.Writeuint8((uint8)match.nScore[1]);
	cMsg.Writeuint8((uint8)(match.pArena ? match.pArena->nIndex : 0));
	cMsg.Writeuint8((uint8)match.nNumPoints);
	cMsg.Writeuint8(m_eGameType == eGameTypeDiscArena ? 0 : 1);
	cMsg.Writeuint8((uint8)match.nRound);
	cMsg.Writeuint8((uint8)match.nRounds);
	cMsg.Writefloat(match.fEndTime - Now());
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void CDiscArenaRules::SendCountdown(uint16 nSeconds) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubGameCountdown);
	cMsg.Writeuint16(nSeconds);
	SendToAll(cMsg.Read());
}

// Retail 0x10048030 (message part).
void CDiscArenaRules::SendGameInfo() const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubGameInfo);
	if (m_eGameType == eGameTypeDiscArena)
		cMsg.Writefloat(m_fGameEndTime > 0.0f ? m_fGameEndTime - Now() : -1.0f);
	else
		cMsg.Writeuint8((uint8)BracketNumRounds());
	SendToAll(cMsg.Read());
}

// Retail 0x10049d80: Disc Arena, all the teams with the most match wins win; Disc Tournament, the champion.
// Each player of a winning team (not a spectator) gets one game win.
void CDiscArenaRules::SendResults()
{
	std::vector<int> lstWinners;
	if (m_eGameType == eGameTypeDiscArena)
	{
		int nBest = -1;
		for (int t = 0; t < m_nNumTeams; t++)
		{
			if (!m_aTeams[t].lstClients.empty())
				nBest = LTMAX(nBest, (int)m_aTeams[t].nWins);
		}
		for (int t = 0; t < m_nNumTeams; t++)
		{
			if (!m_aTeams[t].lstClients.empty() && m_aTeams[t].nWins >= nBest)
				lstWinners.push_back(t);
		}
	}
	else if (BracketTeam(m_aBracketPairs[kNumBracketPairs - 1].nWinner) >= 0)
		lstWinners.push_back(BracketTeam(m_aBracketPairs[kNumBracketPairs - 1].nWinner));

	for (size_t w = 0; w < lstWinners.size(); w++)
	{
		const std::vector<uint32>& lstClients = m_aTeams[lstWinners[w]].lstClients;
		for (size_t i = 0; i < lstClients.size(); i++)
		{
			PlayerInfo& info = GetInfo(lstClients[i]);
			if (info.eState != kPlayerOut)
			{
				info.nGameWins++;
				SendPlayerUpdate(lstClients[i], LTNULL);
			}
		}
		g_pLTServer->CPrint("DiscArena: team %d wins the game with %d match wins.", lstWinners[w], (int)m_aTeams[lstWinners[w]].nWins);
	}

	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubGameResult);
	cMsg.Writeuint8((uint8)lstWinners.size());
	cMsg.Writeuint8(0);
	cMsg.Writeuint8(0);
	for (size_t w = 0; w < lstWinners.size(); w++)
		cMsg.Writeuint8((uint8)lstWinners[w]);
	SendToAll(cMsg.Read());
}

void CDiscArenaRules::WriteState(char* szBuf, uint32 nBufLen) const
{
	std::string s = "{\"gameRunning\":";
	s += m_bGameRunning ? "true" : "false";
	char szTmp[256];
	snprintf(szTmp, sizeof(szTmp), ",\"teams\":%d,\"queue\":%d,\"matches\":[", m_nNumTeams, (int)m_lstQueue.size());
	s += szTmp;
	for (std::list<Match*>::const_iterator it = m_lstMatches.begin(); it != m_lstMatches.end(); ++it)
	{
		const Match& m = **it;
		snprintf(szTmp, sizeof(szTmp), "%s{\"arena\":%d,\"state\":%d,\"teams\":[%d,%d],\"score\":[%d,%d],\"toWin\":%d}",
			it == m_lstMatches.begin() ? "" : ",", m.pArena ? m.pArena->nIndex + 1 : 0, (int)m.eState, m.nTeam[0], m.nTeam[1], m.nScore[0], m.nScore[1], m.nPointsToWin);
		s += szTmp;
	}
	s += "],\"players\":[";
	for (std::map<uint32, PlayerInfo>::const_iterator it = m_mapPlayers.begin(); it != m_mapPlayers.end(); ++it)
	{
		snprintf(szTmp, sizeof(szTmp), "%s{\"client\":%u,\"team\":%d,\"state\":%d,\"gameWins\":%d}",
			it == m_mapPlayers.begin() ? "" : ",", it->first, it->second.nTeam, it->second.eState, (int)it->second.nGameWins);
		s += szTmp;
	}
	s += "],\"teamWins\":[";
	for (int t = 0; t < m_nNumTeams; t++)
	{
		snprintf(szTmp, sizeof(szTmp), "%s%d", t ? "," : "", (int)m_aTeams[t].nWins);
		s += szTmp;
	}
	s += "]}";
	LTStrCpy(szBuf, s.c_str(), nBufLen);
}
