// ----------------------------------------------------------------------- //
//
// MODULE  : DerezRules.cpp
//
// PURPOSE : The rules of the retail Derez and Team Derez games (game types 4 and 8)
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "DerezRules.h"
#include "ArenaStartPoint.h"
#include "MPRulesHelpers.h"
#include "PlayerObj.h"
#include "TronPlayerObj.h"
#include "ServerMissionMgr.h"
#include "TeamMgr.h"
#include "MsgIDs.h"
#include <algorithm>

namespace
{
	// Sub ids of message 200 in Derez and Team Derez (client CSHELL 0x10010280).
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

	const float kTimeWarnings[3] = { 30.0f, 15.0f, 5.0f };	// 0x10285c44
	const int kMaxPingStrikes = 10;
	const float kPingCheckPeriod = 0.5f;					// 0x10285c40
	const float kMapChangeDelay = 10.0f;					// 0x10285c3c
	const float kNextGameExtraDelay = 5.0f;				// 0x10285c38

	// The team colours of the host page (CSHELL 0x100645a2): the ids 0..7.
	const uint8 kNumColors = 8;
	// Retail 0x1004eb10 puts all the players of Derez on this team.
	const int kDerezTeam = 0;

	float Now() { return g_pLTServer->GetTime(); }

	uint32 ClientIdOf(CPlayerObj* pPlayer)
	{
		return (pPlayer && pPlayer->GetClient()) ? g_pLTServer->GetClientID(pPlayer->GetClient()) : (uint32)-1;
	}

	CPlayerObj* PlayerOf(uint32 nClientId)
	{
		HCLIENT hClient = g_pLTServer->GetClientHandle(nClientId);
		return hClient ? (CPlayerObj*)g_pLTServer->GetClientUserData(hClient) : LTNULL;
	}
}

CDerezRules* CDerezRules::s_pInstance = LTNULL;

CDerezRules::CDerezRules()
{
	m_eGameType = eGameTypeDeathmatch;
	m_nNumMaps = 1;
	m_bRunning = false;
	m_bMapChangePending = false;
	m_bMapChangeNoticePending = false;
	m_fNextEventTime = 0.0f;
	m_fNextCountdownTick = 0.0f;
	m_nGamesOnMap = 0;
	m_fLastPingCheck = 0.0f;
	m_fGameEndTime = -1.0f;
	m_fNextTimeWarning = -1.0f;
	m_nTimeWarning = 0;
	m_nTeamA = m_Options.nTeamColor[0];
	m_nTeamB = m_Options.nTeamColor[1];
	m_nSpectatorColor = kNumColors - 1;
	m_nStartPointIndex = 0;
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aTeams[i].nId = (uint8)i;
	s_pInstance = this;
}

CDerezRules::~CDerezRules()
{
	if (s_pInstance == this)
		s_pInstance = LTNULL;
}

// Retail 0x1004d670. In Team Derez the team ids are the colours of the host (team manager +0x334, +0x335), and the
// spectators get the last colour below 8 that no team has (+0x336). Retail refuses two equal colours.
void CDerezRules::Init(GameType eGameType, const DerezGameOptions& options, uint32 nNumMaps)
{
	m_eGameType = eGameType;
	m_Options = options;
	m_nNumMaps = nNumMaps;
	if (!IsTeamGame())
	{
		m_aTeams[kDerezTeam].nMaxMembers = TronTeamRecord::kSpectatorTeam;
		g_pLTServer->CPrint("Derez: derez limit %d, time limit %d min, %d games per map, pre-game delay %d s, max ping %d, %d maps.", (int)m_Options.nWinLimit,
			(int)m_Options.nTimeLimit, (int)m_Options.nGamesPerMap, (int)m_Options.nPreGameDelay, (int)m_Options.nMaxPing, (int)m_nNumMaps);
		return;
	}
	m_nTeamA = m_Options.nTeamColor[0];
	m_nTeamB = m_Options.nTeamColor[1];
	if (m_nTeamA == m_nTeamB || m_nTeamA >= kNumColors || m_nTeamB >= kNumColors)
	{
		const DerezGameOptions defaults;
		g_pLTServer->CPrint("Derez: the team colours %d and %d are not valid. The game uses the default colours.", (int)m_nTeamA, (int)m_nTeamB);
		m_nTeamA = defaults.nTeamColor[0];
		m_nTeamB = defaults.nTeamColor[1];
	}
	for (m_nSpectatorColor = kNumColors - 1; m_nSpectatorColor == m_nTeamA || m_nSpectatorColor == m_nTeamB; )
		m_nSpectatorColor--;
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aTeams[i].nMaxMembers = IsGameTeam(i) ? m_Options.nMaxTeamSize : 0;
	g_pLTServer->CPrint("Derez: teams %d \"%s\" and %d \"%s\", %d players each; derez limit %d, time limit %d min, %d games per map, pre-game delay %d s, max ping %d, %d maps.",
		(int)m_nTeamA, m_Options.sTeamName[0].c_str(), (int)m_nTeamB, m_Options.sTeamName[1].c_str(), (int)m_Options.nMaxTeamSize, (int)m_Options.nWinLimit,
		(int)m_Options.nTimeLimit, (int)m_Options.nGamesPerMap, (int)m_Options.nPreGameDelay, (int)m_Options.nMaxPing, (int)m_nNumMaps);
}

bool CDerezRules::IsGameTeam(int nTeam) const
{
	return IsTeamGame() ? (nTeam == m_nTeamA || nTeam == m_nTeamB) : (nTeam == kDerezTeam);
}

// Retail 0x1004db00.
void CDerezRules::OnLevelStart()
{
	m_bRunning = false;
	m_bMapChangePending = m_bMapChangeNoticePending = false;
	m_nGamesOnMap = 0;
	m_fLastPingCheck = 0.0f;
	m_fGameEndTime = m_fNextTimeWarning = -1.0f;
	m_nTimeWarning = 0;
	m_fNextEventTime = Now() + (float)m_Options.nPreGameDelay;
	m_fNextCountdownTick = NextCountdownTick(m_fNextEventTime, 1.0f, 0.0f);
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aTeams[i].Reset();

	m_lstStartPoints.clear();
	const GameStartPoint::StartPointList& lstPoints = GameStartPoint::GetStartPointList();
	for (GameStartPoint::StartPointList::const_iterator it = lstPoints.begin(); it != lstPoints.end(); ++it)
	{
		if (ArenaStartPoint* pPoint = dynamic_cast<ArenaStartPoint*>(*it))
			m_lstStartPoints.push_back(pPoint);
	}
	m_nStartPointIndex = m_lstStartPoints.empty() ? 0 : (uint32)rand() % (uint32)m_lstStartPoints.size();
	g_pLTServer->CPrint("Derez: %d start points.", (int)m_lstStartPoints.size());
}

void CDerezRules::OnLevelEnd()
{
	m_lstStartPoints.clear();
	m_lstPendingSpawns.clear();
}

// Retail 0x1004fae0, for each spawn of the rules.
GameStartPoint* CDerezRules::TakeStartPoint(CPlayerObj* pPlayer)
{
	return PickRotatingStartPoint(m_lstStartPoints, m_nStartPointIndex, pPlayer);
}

// ----------------------------------------------------------------------- //
// Players and teams
// ----------------------------------------------------------------------- //

int CDerezRules::GetTeamOfClient(uint32 nClientId) const
{
	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		const std::vector<uint32>& lst = m_aTeams[t].lstMembers;
		if (std::find(lst.begin(), lst.end(), nClientId) != lst.end())
			return t;
	}
	return -1;
}

// Retail 0x1004ec69..0x1004ecb7: a player is frozen between the games, and always on the spectator team.
bool CDerezRules::IsFrozen(uint32 nClientId) const
{
	return !m_bRunning || GetTeamOfClient(nClientId) == TronTeamRecord::kSpectatorTeam;
}

// Retail 0x10133530. The port copies the change to CTeamMgr, which has the two teams of the game as 0 and 1.
void CDerezRules::MoveClient(uint32 nClientId, int nTeam)
{
	const int nOld = GetTeamOfClient(nClientId);
	if (nOld >= 0)
	{
		std::vector<uint32>& lst = m_aTeams[nOld].lstMembers;
		lst.erase(std::remove(lst.begin(), lst.end(), nClientId), lst.end());
	}
	if (nTeam >= 0)
		m_aTeams[nTeam].lstMembers.push_back(nClientId);

	if (!IsTeamGame())
		return;
	if (IsGameTeam(nTeam))
		CTeamMgr::Instance().AddPlayer(nClientId, (uint8)(nTeam == m_nTeamA ? 0 : 1));
	else
		CTeamMgr::Instance().RemovePlayer(nClientId);

	// Retail 0x1004f44e..0x1004f48b: in Team Derez, the players wear the team colour. The spectators wear a colour of no team.
	CPlayerObj* pPlayer = nTeam >= 0 ? PlayerOf(nClientId) : LTNULL;
	if (pPlayer)
		pPlayer->SetModelColor(nTeam == TronTeamRecord::kSpectatorTeam ? m_nSpectatorColor : nTeam);
}

// Retail 0x1004eb10 (team) and 0x1004eb50. The engine spawns the player, so the port does not queue a spawn here.
void CDerezRules::OnPlayerAdded(CPlayerObj* pPlayer)
{
	const uint32 nClientId = ClientIdOf(pPlayer);
	if (nClientId == (uint32)-1)
		return;
	if (GetTeamOfClient(nClientId) < 0)
		MoveClient(nClientId, IsTeamGame() ? (int)TronTeamRecord::kSpectatorTeam : kDerezTeam);
	const int nTeam = GetTeamOfClient(nClientId);
	SendSettings(pPlayer->GetClient());
	SendTeamTable(pPlayer->GetClient());
	SendTeamChange(nClientId, nTeam, LTNULL);
	SendTeamUpdate(nTeam, LTNULL);
	if (m_bMapChangePending)
		SendNextLevel(pPlayer->GetClient());
	g_pLTServer->CPrint("Derez: client %u is on team %d.", nClientId, nTeam);
}

// The port sends these when the client has loaded the world (MID_CLIENT_LOADED): before that, the post-load
// screen of the client replaces the team screen of sub 0x35.
// The client sends the message again when the team screen closes. Retail gives the default subroutines only at a
// respawn (0x10076ccc), so only the first message gives those of the first life.
void CDerezRules::OnClientLoaded(CPlayerObj* pPlayer, bool bFirstLoad)
{
	if (!pPlayer || !pPlayer->GetClient())
		return;
	CTronPlayerObj* pTronPlayer = dynamic_cast<CTronPlayerObj*>(pPlayer);
	if (pTronPlayer && bFirstLoad)
		pTronPlayer->AcquireLevelSubroutines();
	SendFrozen(pPlayer->GetClient());
	if (IsTeamGame())
		SendGameStart(pPlayer->GetClient());
}

// Retail 0x1004eb80.
void CDerezRules::OnClientExit(HCLIENT hClient)
{
	const uint32 nClientId = g_pLTServer->GetClientID(hClient);
	const int nTeam = GetTeamOfClient(nClientId);
	m_lstPendingSpawns.remove(nClientId);
	m_mapPingStrikes.erase(nClientId);
	if (nTeam < 0)
		return;
	MoveClient(nClientId, -1);
	SendTeamUpdate(nTeam, LTNULL);
}

// Retail 0x1004f200: move the client, respawn it, tell all clients (sub 0x51) and send the two team updates.
void CDerezRules::ChangeTeam(uint32 nClientId, int nTeam)
{
	const int nOld = GetTeamOfClient(nClientId);
	CPlayerObj* pPlayer = PlayerOf(nClientId);
	if (!pPlayer || nOld == nTeam)
		return;
	// Retail 0x10133530: a full team sends the player to the spectators.
	if (nTeam != TronTeamRecord::kSpectatorTeam && m_aTeams[nTeam].lstMembers.size() >= m_aTeams[nTeam].nMaxMembers)
	{
		g_pLTServer->CPrint("Derez: team %d is full (%d players).", nTeam, (int)m_aTeams[nTeam].nMaxMembers);
		nTeam = TronTeamRecord::kSpectatorTeam;
		if (nOld == nTeam)
			return;
	}
	m_mapPingStrikes[nClientId] = 0;
	MoveClient(nClientId, nTeam);

	// Retail 0x1004f300..0x1004f358: a team change sets the derezzes of the player to 0. If the player goes to the
	// spectators, the old team also loses the derezzes of the player.
	CPlayerScore* pScore = pPlayer->GetPlayerScore();
	const int32 nFrags = pScore->GetFrags();
	if (nTeam == TronTeamRecord::kSpectatorTeam && nFrags > 0 && nOld >= 0 && nOld < TronTeamRecord::kSpectatorTeam)
		m_aTeams[nOld].nScore = (int16)(m_aTeams[nOld].nScore - nFrags);
	pScore->SetValues(pScore->GetScore(), 0, pScore->GetTags());
	pScore->UpdateClients();

	QueueRespawn(pPlayer);
	RespawnPendingPlayers();
	SendTeamChange(nClientId, nTeam, LTNULL);
	SendTeamUpdate(nOld, LTNULL);
	SendTeamUpdate(nTeam, LTNULL);
	g_pLTServer->CPrint("Derez: client %u is on team %d.", nClientId, nTeam);
}

// Retail OnMessage 0x1004f030 takes only sub 0x51 (0x1004f070).
bool CDerezRules::OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	if (pMsg->Readuint8() != kSubTeamChange)
		return false;
	const uint32 nClientId = pMsg->Readuint32();
	const int nTeam = pMsg->Readuint8();
	if (nClientId != g_pLTServer->GetClientID(hSender))
	{
		g_pLTServer->CPrint("Derez: client %u asks a team for client %u. The message is ignored.", g_pLTServer->GetClientID(hSender), nClientId);
		return true;
	}
	if (!IsGameTeam(nTeam) && nTeam != TronTeamRecord::kSpectatorTeam)
	{
		g_pLTServer->CPrint("Derez: client %u asks for team %d, which is not a team of this game.", nClientId, nTeam);
		return true;
	}
	uint16 nPing = 0;
	if (nTeam != TronTeamRecord::kSpectatorTeam && !CheckPing(PlayerOf(nClientId), nPing))
	{
		SendPingRefusal(hSender, nPing);
		return true;
	}
	ChangeTeam(nClientId, nTeam);
	return true;
}

// Retail 0x100df145..0x100df292, the team part: the killer team gets +1, a suicide or a team kill of Team Derez -1,
// a death without a killer -1 for the victim team. Both teams must be below 16.
void CDerezRules::OnPlayerDeath(CPlayerObj* pVictim)
{
	const int nVictimTeam = GetTeamOfClient(ClientIdOf(pVictim));
	CPlayerObj* pKiller = dynamic_cast<CPlayerObj*>(g_pLTServer->HandleToObject(pVictim->GetDestructible()->GetLastDamager()));
	int nTeam = nVictimTeam;
	int nChange = -1;
	if (pKiller && pKiller != pVictim)
	{
		nTeam = GetTeamOfClient(ClientIdOf(pKiller));
		nChange = (IsTeamGame() && nTeam == nVictimTeam) ? -1 : 1;
		if (nVictimTeam < 0 || nVictimTeam >= TronTeamRecord::kSpectatorTeam)
			return;
	}
	if (nTeam < 0 || nTeam >= TronTeamRecord::kSpectatorTeam)
		return;
	m_aTeams[nTeam].nScore = (int16)(m_aTeams[nTeam].nScore + nChange);
	SendTeamUpdate(nTeam, LTNULL);
	g_pLTServer->CPrint("Derez: team %d derezzes %d.", nTeam, m_aTeams[nTeam].nScore);
}

// Retail 0x1004f8f0.
void CDerezRules::QueueRespawn(CPlayerObj* pPlayer)
{
	const uint32 nClientId = ClientIdOf(pPlayer);
	if (nClientId != (uint32)-1 && std::find(m_lstPendingSpawns.begin(), m_lstPendingSpawns.end(), nClientId) == m_lstPendingSpawns.end())
		m_lstPendingSpawns.push_back(nClientId);
}

// Retail shell slot 0x1005ed40.
void CDerezRules::OnRespawnRequest(CPlayerObj* pPlayer)
{
	QueueRespawn(pPlayer);
	RespawnPendingPlayers();
}

// Retail 0x1004fa00 and 0x1004ec10.
void CDerezRules::RespawnPendingPlayers()
{
	std::list<uint32> lstPending;
	lstPending.swap(m_lstPendingSpawns);
	for (std::list<uint32>::iterator it = lstPending.begin(); it != lstPending.end(); ++it)
	{
		CPlayerObj* pPlayer = PlayerOf(*it);
		if (!pPlayer || !pPlayer->GetClient())
			continue;
		CTronPlayerObj* pTronPlayer = dynamic_cast<CTronPlayerObj*>(pPlayer);
		if (pTronPlayer)
		{
			pTronPlayer->RecallArenaDiscs();
			pTronPlayer->ClearDeathmatchPowerups();
		}
		pPlayer->Respawn();
		pPlayer->ResetAfterDeath();
		if (pTronPlayer)
			pTronPlayer->AcquireLevelSubroutines();
		SendFrozen(pPlayer->GetClient());
	}
}

// Retail 0x1004fa60.
bool CDerezRules::CheckPing(CPlayerObj* pPlayer, uint16& nPing) const
{
	nPing = 0;
	if (!pPlayer || !m_Options.nMaxPing || !pPlayer->GetClient())
		return true;
	float fPing = 0.0f;
	g_pLTServer->GetClientPing(pPlayer->GetClient(), fPing);
	nPing = (uint16)(LTMAX(fPing, 0.0f) + 0.5f);
	return nPing <= m_Options.nMaxPing;
}

// Retail 0x1004e6f0: more than 10 checks over MaxPing, 0.5 s apart, send the player to the spectators. A good check
// takes one strike away.
void CDerezRules::UpdatePings()
{
	if (!m_Options.nMaxPing || Now() <= m_fLastPingCheck + kPingCheckPeriod)
		return;
	for (int t = 0; t < TronTeamRecord::kSpectatorTeam; t++)
	{
		const std::vector<uint32> lstMembers = m_aTeams[t].lstMembers;
		for (size_t i = 0; i < lstMembers.size(); i++)
		{
			CPlayerObj* pPlayer = PlayerOf(lstMembers[i]);
			if (!pPlayer)
				continue;
			int& nStrikes = m_mapPingStrikes[lstMembers[i]];
			uint16 nPing = 0;
			if (CheckPing(pPlayer, nPing))
			{
				if (nStrikes > 0)
					nStrikes--;
			}
			else if (++nStrikes > kMaxPingStrikes)
			{
				ChangeTeam(lstMembers[i], TronTeamRecord::kSpectatorTeam);
				SendPingRefusal(pPlayer->GetClient(), nPing);
			}
		}
	}
	m_fLastPingCheck = Now();
}

// ----------------------------------------------------------------------- //
// The game
// ----------------------------------------------------------------------- //

// Retail 0x1004dd00 and 0x1004de30.
void CDerezRules::StartGame()
{
	m_bRunning = true;
	if (m_Options.nTimeLimit > 0)
	{
		m_fGameEndTime = Now() + (float)m_Options.nTimeLimit * 60.0f;
		m_fNextTimeWarning = m_fGameEndTime - kTimeWarnings[0];
		m_nTimeWarning = 0;
	}
	else
	{
		m_fGameEndTime = m_fNextTimeWarning = -1.0f;
		m_nTimeWarning = (int)ARRAY_LEN(kTimeWarnings);
	}
	m_mapPingStrikes.clear();
	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		m_aTeams[t].Reset();
		const std::vector<uint32>& lstMembers = m_aTeams[t].lstMembers;
		if (!lstMembers.empty())
			SendTeamUpdate(t, LTNULL);
		for (size_t i = 0; i < lstMembers.size(); i++)
		{
			CPlayerObj* pPlayer = PlayerOf(lstMembers[i]);
			if (!pPlayer)
				continue;
			CPlayerScore* pScore = pPlayer->GetPlayerScore();
			pScore->SetValues(0, 0, 0);
			pScore->UpdateClients();
			SendFrozen(pPlayer->GetClient());
		}
	}
	SendGameStart(LTNULL);
	SendCountdown(0);
	g_pLTServer->CPrint("Derez: game %d starts.", m_nGamesOnMap + 1);
}

// Retail 0x1004e1d0.
void CDerezRules::EndGame()
{
	SendResults();
	m_bRunning = false;
	m_fGameEndTime = m_fNextTimeWarning = -1.0f;
	m_nTimeWarning = 0;
	if (++m_nGamesOnMap >= m_Options.nGamesPerMap && m_nNumMaps > 1)
	{
		m_bMapChangePending = m_bMapChangeNoticePending = true;
		m_fNextEventTime = Now() + kMapChangeDelay;
	}
	else
	{
		m_fNextEventTime = Now() + (float)m_Options.nPreGameDelay + kNextGameExtraDelay;
		m_fNextCountdownTick = NextCountdownTick(m_fNextEventTime, 1.0f, m_fNextCountdownTick) + kNextGameExtraDelay;
	}
	g_pLTServer->CPrint("Derez: the game is over (%d of %d on this map).", m_nGamesOnMap, (int)m_Options.nGamesPerMap);
	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		for (size_t i = 0; i < m_aTeams[t].lstMembers.size(); i++)
			QueueRespawn(PlayerOf(m_aTeams[t].lstMembers[i]));
	}
	RespawnPendingPlayers();
}

// Retail 0x1004e90d..0x1004e9ac: the end time, or a player of any team with WinLimit derezzes.
bool CDerezRules::IsGameOver() const
{
	if (m_fGameEndTime > 0.0f && Now() > m_fGameEndTime)
	{
		g_pLTServer->CPrint("Derez: the time limit is reached.");
		return true;
	}
	for (int t = 0; t < TronTeamRecord::kSpectatorTeam; t++)
	{
		for (size_t i = 0; i < m_aTeams[t].lstMembers.size(); i++)
		{
			CPlayerObj* pPlayer = PlayerOf(m_aTeams[t].lstMembers[i]);
			if (pPlayer && pPlayer->GetPlayerScore()->GetFrags() >= m_Options.nWinLimit)
			{
				g_pLTServer->CPrint("Derez: %s reaches the derez limit %d.", pPlayer->GetNetUniqueName(), (int)m_Options.nWinLimit);
				return true;
			}
		}
	}
	return false;
}

// Retail 0x1004e580: the notice 5 s before the change, then the next map (0x100d8cb0). Only a failed change ends the wait.
void CDerezRules::UpdateMapChange()
{
	if (m_fNextEventTime > 0.0f && Now() > m_fNextEventTime)
	{
		m_fNextEventTime = -1.0f;
		g_pLTServer->CPrint("Derez: games per map reached, next map.");
		if (!g_pServerMissionMgr->NextRound())
			m_bMapChangePending = m_bMapChangeNoticePending = false;
	}
	else if (m_bMapChangeNoticePending && Now() > m_fNextEventTime - kMapChangeDelay * 0.5f)
	{
		SendNextLevel(LTNULL);
		m_bMapChangeNoticePending = false;
	}
}

// Retail 0x1004e406..0x1004e52a.
void CDerezRules::UpdateCountdown()
{
	if (Now() > m_fNextEventTime)
	{
		StartGame();
		return;
	}
	if (Now() <= m_fNextCountdownTick)
		return;
	const uint16 nSeconds = (uint16)(m_fNextEventTime - Now() + 0.1f);
	if (nSeconds > 0)
		SendCountdown(nSeconds);
	m_fNextCountdownTick = NextCountdownTick(m_fNextEventTime, 1.0f, m_fNextCountdownTick);
}

// Retail 0x1004e9b0. The retail client reads this message and does nothing (CSHELL 0x100c1510).
void CDerezRules::TimeWarnings()
{
	if (m_fNextTimeWarning == -1.0f || Now() < m_fNextTimeWarning)
		return;
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubTimeWarning);
	cMsg.Writebool(false);
	cMsg.Writeuint8((uint8)kTimeWarnings[m_nTimeWarning]);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	m_nTimeWarning++;
	m_fNextTimeWarning = (m_nTimeWarning < (int)ARRAY_LEN(kTimeWarnings)) ? m_fGameEndTime - kTimeWarnings[m_nTimeWarning] : -1.0f;
}

// Retail 0x1004e3a0.
void CDerezRules::Update()
{
	if (m_bMapChangePending)
	{
		UpdateMapChange();
	}
	else if (!m_bRunning)
	{
		UpdateCountdown();
	}
	else
	{
		UpdatePings();
		if (IsGameOver())
			EndGame();
		else
			TimeWarnings();
	}
	RespawnPendingPlayers();
}

// ----------------------------------------------------------------------- //
// Client messages
// ----------------------------------------------------------------------- //

void CDerezRules::WriteHeader(ILTMessage_Write* pMsg, uint8 nSub) const
{
	pMsg->Writeuint8(MID_DISC_ARENA);
	pMsg->Writeuint8(nSub);
}

// Retail 0x1004ee80: the air control, the derez limit and the time left (-1 without a limit).
void CDerezRules::SendSettings(HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubSettings);
	cMsg.Writeuint8(m_Options.nAirControl);
	cMsg.Writeuint8(m_Options.nWinLimit);
	cMsg.Writefloat(m_fGameEndTime > 0.0f ? m_fGameEndTime - Now() : -1.0f);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void CDerezRules::SendTeamChange(uint32 nClientId, int nTeam, HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubTeamChange);
	cMsg.Writeuint32(nClientId);
	cMsg.Writeuint8((uint8)nTeam);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x101330c0: message 122 to one client, or to all clients with no client.
void CDerezRules::SendTeamUpdate(int nTeam, HCLIENT hClient) const
{
	if (nTeam < 0 || nTeam >= TronTeamRecord::kNumTeams)
		return;
	CAutoMessage cMsg;
	m_aTeams[nTeam].WriteUpdate(cMsg);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x101335f0: team count and team size; in game type 8 also the two teams, the spectator colour and the two
// names of the host; then the 17 team updates. The members go as sub 0x51, as in the Disc Arena rules of the port.
void CDerezRules::SendTeamTable(HCLIENT hClient) const
{
	CAutoMessage cTable;
	WriteHeader(cTable, kSubTeamTable);
	cTable.Writeuint8(IsTeamGame() ? 2 : 1);
	cTable.Writeuint8(IsTeamGame() ? m_Options.nMaxTeamSize : m_aTeams[kDerezTeam].nMaxMembers);
	if (IsTeamGame())
	{
		cTable.Writeuint8(m_nTeamA);
		cTable.Writeuint8(m_nTeamB);
		cTable.Writeuint8(m_nSpectatorColor);
		cTable.WriteString(m_Options.sTeamName[0].c_str());
		cTable.WriteString(m_Options.sTeamName[1].c_str());
	}
	g_pLTServer->SendToClient(cTable.Read(), hClient, MESSAGE_GUARANTEED);

	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		SendTeamUpdate(t, hClient);
		const std::vector<uint32>& lst = m_aTeams[t].lstMembers;
		for (size_t i = 0; i < lst.size(); i++)
			SendTeamChange(lst[i], t, hClient);
	}
}

// Retail 0x1004e0da: sub 0x35 with the time left (-1 without a limit). In game type 8 the client opens the
// team screen when its team is 16 (CSHELL 0x10010980).
void CDerezRules::SendGameStart(HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubGameStart);
	cMsg.Writefloat(m_fGameEndTime > 0.0f ? m_fGameEndTime - Now() : -1.0f);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void CDerezRules::SendCountdown(uint16 nSeconds) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubCountdown);
	cMsg.Writeuint16(nSeconds);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

// Retail sends sub 0x38 and the player record (message 122) at the same events.
void CDerezRules::SendFrozen(HCLIENT hClient) const
{
	SendPlayerUpdate(g_pLTServer->GetClientID(hClient), LTNULL);
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubFrozen);
	cMsg.Writebool(IsFrozen(g_pLTServer->GetClientID(hClient)));
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x10132b30. No Derez rule of retail adds game wins.
void CDerezRules::SendPlayerUpdate(uint32 nClientId, HCLIENT hClient) const
{
	CPlayerObj* pPlayer = PlayerOf(nClientId);
	if (!pPlayer)
		return;
	TronPlayerRecord player;
	player.nClientId = nClientId;
	player.nGameWins = 0;
	player.nDerezzes = (int16)pPlayer->GetPlayerScore()->GetFrags();
	player.nState = IsFrozen(nClientId) ? TronPlayerRecord::kOut : TronPlayerRecord::kInPlay;
	CAutoMessage cMsg;
	player.WriteUpdate(cMsg);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void CDerezRules::SendPingRefusal(HCLIENT hClient, uint16 nPing) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubPingTooHigh);
	cMsg.Writeuint16(nPing);
	cMsg.Writeuint16(m_Options.nMaxPing);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
	g_pLTServer->CPrint("Derez: the ping %d of client %u is over the limit %d.", (int)nPing, g_pLTServer->GetClientID(hClient), (int)m_Options.nMaxPing);
}

void CDerezRules::SendNextLevel(HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubMapChange);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x1004f4c0: sub 0x33 to all clients, the best entry first. Each entry has the derezzes and an index. In game
// type 8 the entries are the teams that have derezzes. In game type 4 they are the players that have derezzes, and
// the index is the place in the member list of team 0. The client finds the winner or the tie from the derezzes.
void CDerezRules::SendResults() const
{
	std::vector<std::pair<int, uint8> > lstEntries;
	if (IsTeamGame())
	{
		for (int t = 0; t < TronTeamRecord::kSpectatorTeam; t++)
		{
			if (m_aTeams[t].nScore > 0)
				lstEntries.push_back(std::make_pair((int)m_aTeams[t].nScore, (uint8)t));
		}
	}
	else
	{
		const std::vector<uint32>& lstMembers = m_aTeams[kDerezTeam].lstMembers;
		for (size_t i = 0; i < lstMembers.size(); i++)
		{
			CPlayerObj* pPlayer = PlayerOf(lstMembers[i]);
			const int nDerezzes = pPlayer ? (int)pPlayer->GetPlayerScore()->GetFrags() : 0;
			if (nDerezzes > 0)
				lstEntries.push_back(std::make_pair(nDerezzes, (uint8)i));
		}
	}
	std::stable_sort(lstEntries.begin(), lstEntries.end(),
		[](const std::pair<int, uint8>& a, const std::pair<int, uint8>& b) { return a.first > b.first; });
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubRoundEnd);
	cMsg.Writeuint8((uint8)lstEntries.size());
	for (size_t i = 0; i < lstEntries.size(); i++)
	{
		cMsg.Writeuint8((uint8)lstEntries[i].first);
		cMsg.Writeuint8(lstEntries[i].second);
	}
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	g_pLTServer->CPrint("Derez: the round ends, %d entries with derezzes.", (int)lstEntries.size());
}

void CDerezRules::WriteState(char* szBuf, uint32 nBufLen) const
{
	std::string s = "{\"gameRunning\":";
	char szTmp[128];
	s += m_bRunning ? "true" : "false";
	snprintf(szTmp, sizeof(szTmp), ",\"games\":%d,\"mapChange\":%s,\"nextEvent\":%.1f,\"timeLeft\":%.1f,\"players\":[", m_nGamesOnMap,
		m_bMapChangePending ? "true" : "false", m_fNextEventTime - Now(), m_fGameEndTime > 0.0f ? m_fGameEndTime - Now() : -1.0f);
	s += szTmp;
	bool bFirst = true;
	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		for (size_t i = 0; i < m_aTeams[t].lstMembers.size(); i++)
		{
			CPlayerObj* pPlayer = PlayerOf(m_aTeams[t].lstMembers[i]);
			snprintf(szTmp, sizeof(szTmp), "%s{\"client\":%u,\"team\":%d,\"derezzes\":%d,\"frozen\":%s}", bFirst ? "" : ",", m_aTeams[t].lstMembers[i], t,
				pPlayer ? (int)pPlayer->GetPlayerScore()->GetFrags() : 0, IsFrozen(m_aTeams[t].lstMembers[i]) ? "true" : "false");
			s += szTmp;
			bFirst = false;
		}
	}
	s += "]}";
	LTStrCpy(szBuf, s.c_str(), nBufLen);
}
