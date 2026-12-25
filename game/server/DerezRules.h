// ----------------------------------------------------------------------- //
//
// MODULE  : DerezRules.h
//
// PURPOSE : The rules of the retail Derez and Team Derez games (game types 4 and 8)
//
// ----------------------------------------------------------------------- //

// Retail Derez rules object (OBJECT.LTO, 0x70 bytes, code 0x1004d590..0x1004fb60, CTronGameServerShell +0x19c10) and
// the team manager it uses (0x10347f40). In Derez, all the players are on team 0. The port keeps the NOLF2 CTeamMgr
// for the friendly fire tests of Team Derez, and copies each team change to it.

#ifndef __DEREZ_RULES_H__
#define __DEREZ_RULES_H__

#include "ltbasetypes.h"
#include "DerezGameOptions.h"
#include "NetDefs.h"
#include "TronTeamRecord.h"
#include <list>
#include <map>
#include <vector>

class ArenaStartPoint;
class CPlayerObj;
class GameStartPoint;
class ILTMessage_Read;
class ILTMessage_Write;

class CDerezRules
{
public:
	CDerezRules();
	~CDerezRules();

	static CDerezRules* Instance() { return s_pInstance; }

	void	Init(GameType eGameType, const DerezGameOptions& options, uint32 nNumMaps);
	void	OnLevelStart();
	void	OnLevelEnd();
	void	Update();
	void	OnPlayerAdded(CPlayerObj* pPlayer);
	void	OnClientLoaded(CPlayerObj* pPlayer, bool bFirstLoad);
	void	OnRespawnRequest(CPlayerObj* pPlayer);
	void	OnClientExit(HCLIENT hClient);
	void	OnPlayerDeath(CPlayerObj* pVictim);
	bool	OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg);
	GameStartPoint*	TakeStartPoint(CPlayerObj* pPlayer);

	int		GetTeamOfClient(uint32 nClientId) const;
	void	WriteState(char* szBuf, uint32 nBufLen) const;

private:
	bool	IsTeamGame() const { return m_eGameType == eGameTypeTeamDeathmatch; }
	bool	IsGameTeam(int nTeam) const;
	bool	IsFrozen(uint32 nClientId) const;

	void	StartGame();
	void	EndGame();
	bool	IsGameOver() const;
	void	UpdateMapChange();
	void	UpdateCountdown();
	void	TimeWarnings();
	void	UpdatePings();
	bool	CheckPing(CPlayerObj* pPlayer, uint16& nPing) const;
	void	QueueRespawn(CPlayerObj* pPlayer);
	void	RespawnPendingPlayers();

	void	MoveClient(uint32 nClientId, int nTeam);
	void	ChangeTeam(uint32 nClientId, int nTeam);

	void	WriteHeader(ILTMessage_Write* pMsg, uint8 nSub) const;
	void	SendSettings(HCLIENT hClient) const;
	void	SendTeamChange(uint32 nClientId, int nTeam, HCLIENT hClient) const;
	void	SendTeamUpdate(int nTeam, HCLIENT hClient) const;
	void	SendTeamTable(HCLIENT hClient) const;
	void	SendGameStart(HCLIENT hClient) const;
	void	SendCountdown(uint16 nSeconds) const;
	void	SendFrozen(HCLIENT hClient) const;
	void	SendPlayerUpdate(uint32 nClientId, HCLIENT hClient) const;
	void	SendPingRefusal(HCLIENT hClient, uint16 nPing) const;
	void	SendNextLevel(HCLIENT hClient) const;
	void	SendResults() const;

	static CDerezRules*	s_pInstance;

	GameType			m_eGameType;
	DerezGameOptions	m_Options;
	uint32				m_nNumMaps;

	bool				m_bRunning;
	bool				m_bMapChangePending;
	bool				m_bMapChangeNoticePending;
	float				m_fNextEventTime;
	float				m_fNextCountdownTick;
	int					m_nGamesOnMap;
	float				m_fLastPingCheck;
	float				m_fGameEndTime;
	float				m_fNextTimeWarning;
	int					m_nTimeWarning;

	TronTeamRecord		m_aTeams[TronTeamRecord::kNumTeams];
	uint8				m_nTeamA;
	uint8				m_nTeamB;
	uint8				m_nSpectatorColor;
	std::map<uint32, int>	m_mapPingStrikes;
	std::list<uint32>	m_lstPendingSpawns;

	std::vector<ArenaStartPoint*>	m_lstStartPoints;
	uint32				m_nStartPointIndex;
};

#endif // __DEREZ_RULES_H__
