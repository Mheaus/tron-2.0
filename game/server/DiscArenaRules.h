// ----------------------------------------------------------------------- //
//
// MODULE  : DiscArenaRules.h
//
// PURPOSE : The rules of the retail Disc Arena and Disc Tournament games.
//
// ----------------------------------------------------------------------- //

// Retail keeps these rules out of the mission manager: CDiscArenaMissionMgr (vtable 0x10288a70) is the
// Deathmatch mission manager. CTronGameServerShell owns a 0xe4-byte rules object at +0x19c0c
// (gamep5 OBJECT.LTO, code 0x10047800..0x1004cfc0). The addresses in this file and in DiscArenaRules.cpp
// are of that build.

#ifndef __DISC_ARENA_RULES_H__
#define __DISC_ARENA_RULES_H__

#include "DiscArenaGameOptions.h"
#include "NetDefs.h"
#include <deque>
#include <list>
#include <map>
#include <vector>

class Arena;
class ArenaStartPoint;
class CPlayerObj;
class GameStartPoint;
class ILTMessage_Read;
class ILTMessage_Write;

// Retail bracket pair (0x1005b030). A slot is a team slot index, -1 for a bye, -2 before it is known.
struct BracketPair
{
	int		nSlotA;
	int		nSlotB;
	int		nIndex;
	int		nWinner;
};

class CDiscArenaRules
{
	public :

		enum
		{
			kNumArenas = 4,
			kSpectatorTeam = 16,
			kNoTeam = -1,
			kNumBracketPairs = 15,
		};

		// The arena state of a player (retail player stats +0x18).
		enum PlayerState
		{
			kPlayerInPlay = 0,		// Alive in a point of a match.
			kPlayerWaiting = 1,		// On a team, waits for a match.
			kPlayerOut = 2,			// A spectator, or out of the tournament.
			kPlayerInMatch = 3,		// In a match, but not in play: dead this point, or before the point starts.
		};

		CDiscArenaRules();
		~CDiscArenaRules();

		static CDiscArenaRules* Instance() { return s_pInstance; }

		bool	Init(GameType eGameType, const DiscArenaGameOptions& options, uint32 nNumMaps);
		void	OnLevelStart();
		void	OnLevelEnd();
		void	Update();

		void	OnPlayerAdded(CPlayerObj* pPlayer);
		void	OnPlayerDeath(CPlayerObj* pPlayer);
		void	OnRespawnRequest(CPlayerObj* pPlayer);
		void	OnClientExit(HCLIENT hClient);
		bool	OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg);

		// The start point that the rules chose for the next respawn of the player, or NULL.
		GameStartPoint*	TakeStartPoint(CPlayerObj* pPlayer);

		// Test bot state.
		// Two players of one team, not the spectator team (retail CPlayerObj slot 26).
		bool	AreTeamMates(CPlayerObj* pA, CPlayerObj* pB) const;

		int		GetTeamOfClient(uint32 nClientId) const;
		int		GetPlayerState(uint32 nClientId) const;
		int		GetArenaOfClient(uint32 nClientId) const;
		int		GetGameWins(uint32 nClientId) const;
		void	WriteState(char* szBuf, uint32 nBufLen) const;

	private :

		struct ArenaInfo
		{
			int								nIndex;
			bool							bBusy;
			uint32							nSpectatorIndex;
			uint32							nTeamIndex;
			Arena*							pArena;
			std::vector<ArenaStartPoint*>	lstSpectatorPoints;
			std::vector<ArenaStartPoint*>	lstTeamPoints[2];
		};

		struct Match
		{
			enum State
			{
				kIdle,
				kCountdown,
				kInPlay,
				kBetweenPoints,
				kOver,
				kFinished,
			};

			State		eState;
			ArenaInfo*	pArena;
			float		fTimeLimit;
			float		fEndTime;
			int			nPointsToWin;
			int			nNumPoints;
			int			nTeam[2];
			int			nScore[2];
			int			nDeaths[2];
			int			nWinner;
			int			nBracketSlot[2];
			int			nBracketPair;
			int			nRound;
			int			nRounds;
			float		fPointStart;
			float		fNextPoint;
			float		fOverUntil;
			float		fLastTick;
		};

		struct Team
		{
			std::vector<uint32>	lstClients;
			int16				nWins;
			int16				nLosses;
			int					nState;			// 0 in play, 1 idle, 2 just lost a tournament match.
			float				fTimer;
			std::vector<int>	lstArenaAge;	// Retail 0x10132fb0: the matches since the team played in each arena.
		};

		struct PlayerInfo
		{
			int		nTeam;
			int		eState;
			int16	nGameWins;
			int		nPingStrikes;
		};

		// Players and teams.
		CPlayerObj*	GetPlayer(uint32 nClientId) const;
		uint32		GetClientId(CPlayerObj* pPlayer) const;
		PlayerInfo&	GetInfo(uint32 nClientId);
		void		SetPlayerState(uint32 nClientId, int eState);
		void		SetDerezzes(uint32 nClientId, int nDerezzes);
		void		ScoreKill(CPlayerObj* pVictim);
		int			GetNumTeams() const { return m_nNumTeams; }
		Team&		GetTeam(int nTeam) { return m_aTeams[nTeam]; }
		int			CountTeamsWithPlayers() const;
		void		ChangeTeam(uint32 nClientId, int nTeam);
		void		RemoveFromTeam(uint32 nClientId);
		void		LeaveTeam(HCLIENT hClient);
		bool		CheckPing(CPlayerObj* pPlayer, uint16& nPing) const;

		// Arenas.
		void		BuildArenas();
		void		ClearArenas();
		int			CountFreeArenas() const;
		ArenaInfo*	AllocArena(int nTeamA, int nTeamB);
		ArenaStartPoint* GetSpectatorStartPoint(ArenaInfo& arena, CPlayerObj* pPlayer);
		ArenaStartPoint* GetTeamStartPoint(ArenaInfo& arena, int nSide, CPlayerObj* pPlayer);
		void		SendArenaCommand(ArenaInfo& arena, int nEvent);
		void		PlaceSpectator(CPlayerObj* pPlayer, int nArena);
		void		PlaceTeamAsSpectators(int nTeam, int nArena);
		void		SpawnPendingPlayers();
		void		RemoveTeamFromPending(int nTeam);
		void		RespawnAt(CPlayerObj* pPlayer, ArenaStartPoint* pPoint);

		// Matches.
		Match*		StartMatch(int nTeamA, int nTeamB, ArenaInfo* pArena, bool bLongCountdown, int nRound, int nRounds, const struct BracketPair* pPair);
		void		UpdateMatch(Match& match);
		void		StartPoint(Match& match, float fDelay);
		void		EndPoint(Match& match, int nWinnerSide);
		void		OnMatchTimeLimit(Match& match);
		void		OnMatchPlayerDeath(Match& match, CPlayerObj* pPlayer);
		int			OnMatchPlayerLeave(Match& match, CPlayerObj* pPlayer);
		void		StopMatch(Match& match);
		void		DecideWinner(Match& match);
		int			GetWinnerSide(const Match& match) const { return match.nWinner >= 0 ? match.nWinner : 0; }
		bool		IsOnTeam(int nTeam, CPlayerObj* pPlayer) const;
		Match*		FindMatchOfPlayer(CPlayerObj* pPlayer);
		void		RemovePlayerFromMatches(CPlayerObj* pPlayer);

		// The game.
		void		StartArenaGame();
		void		StartTournamentGame();
		void		ResetForNewGame();
		void		EndGame();
		void		UpdateArena();
		void		UpdateTournament();
		bool		IsArenaGameOver() const;
		void		TimeWarnings();
		void		UpdatePings();
		void		UpdateCountdown(bool bTournament);

		// The Disc Arena queue of teams (retail rules +0xdc, 0x10019da0).
		void		QueueClear();
		void		QueuePush(int nTeam);
		void		QueuePushPair(int nTeamA, int nTeamB);
		void		QueueRemove(int nTeam);
		bool		QueuePopPair(int& nTeamA, int& nTeamB);

		// The Disc Tournament bracket (retail rules +0x58, 0x1005b040): single elimination, 16 seeds.
		void		BracketReset();
		void		BracketBuild(const std::vector<int>& lstTeams);
		void		BracketPlace(int nSlot, int nPair);
		void		BracketResolveByes(bool bInitial);
		void		BracketReport(const BracketPair& pair, int nWinnerSlot, bool bResolve);
		bool		BracketNextPair(BracketPair& pair);
		int			BracketLeadingByes() const;
		int			BracketNumRounds() const;
		int			BracketTeam(int nSlot) const;
		void		BracketClearSlot(int nSlot);
		void		NotifyBye(int nTeam);

		// Client messages (retail message 200 and a sub id).
		void		WriteHeader(ILTMessage_Write* pMsg, uint8 nSub) const;
		void		SendToAll(ILTMessage_Read* pMsg) const;
		void		SendToTeam(ILTMessage_Read* pMsg, int nTeam, bool bInMatchOnly = false) const;
		void		SendSettings(HCLIENT hClient) const;
		void		SendTeamTable(HCLIENT hClient) const;
		void		SendTeamUpdate(int nTeam, HCLIENT hClient) const;
		void		SendPlayerUpdate(uint32 nClientId, HCLIENT hClient) const;
		void		SendMatchInfo(const Match& match, bool bQuiet, bool bClearList, HCLIENT hClient) const;
		void		SendCountdown(uint16 nSeconds) const;
		void		SendGameInfo() const;
		void		SendResults();
		void		SendSubOnly(uint8 nSub, HCLIENT hClient) const;

		static CDiscArenaRules*	s_pInstance;

		GameType				m_eGameType;
		DiscArenaGameOptions	m_Options;
		float					m_fMatchTimeLimit;
		float					m_fTimeLimit;
		float					m_fPreGameDelay;
		uint32					m_nNumMaps;

		bool					m_bBuilt;
		bool					m_bGameRunning;
		bool					m_bMapChangePending;
		bool					m_bMapChangeNoticePending;
		float					m_fNextEventTime;
		float					m_fNextCountdownTick;
		int						m_nGamesOnMap;
		float					m_fLastPingCheck;
		float					m_fGameEndTime;
		float					m_fNextTimeWarning;
		int						m_nTimeWarning;

		int						m_nNumTeams;
		Team					m_aTeams[kSpectatorTeam + 1];
		std::map<uint32, PlayerInfo>	m_mapPlayers;
		std::map<uint32, GameStartPoint*>	m_mapStartPoints;

		ArenaInfo				m_aArenas[kNumArenas];
		std::list<Match*>		m_lstMatches;
		std::list<uint32>		m_lstPendingSpawns;

		std::list<int>			m_lstQueue;
		bool					m_bQueueOpen;

		std::vector<int>		m_lstBracket;		// Team of each slot, -1 for a slot that lost its team.
		BracketPair				m_aBracketPairs[kNumBracketPairs];
		std::deque<BracketPair>	m_lstBracketReady;
		int						m_nBracketSkip;
		bool					m_bBracketFinished;
};

#endif // __DISC_ARENA_RULES_H__
