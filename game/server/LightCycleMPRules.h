// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleMPRules.h
//
// PURPOSE : The rules of the multiplayer light cycle game (retail game type 7)
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_MP_RULES_H__
#define __LIGHT_CYCLE_MP_RULES_H__

#include "ltbasetypes.h"
#include "LightCycleMPGameOptions.h"
#include <vector>

class CPlayerObj;
class GameStartPoint;
class ILTMessage_Read;
class ILTMessage_Write;

// Retail keeps these rules in a 0xb4-byte object that CTronGameServerShell owns at +0x19c14 (ctor 0x10054910,
// init 0x10054aa0, code up to 0x10058200). A game is a series of races. At most 8 players race; the other players
// watch. A cycle that hits a trail gives a point to the owner of the trail. The last rider wins the race.
class CLightCycleMPRules
{
	public :

		enum
		{
			kMaxRacers = 8,
			kSpectatorTeam = 16,
			kNoTeam = -1,
		};

		// Retail rules +0x30.
		enum State
		{
			kState_Idle = 0,
			kState_Countdown = 1,
			kState_Racing = 2,
			kState_RaceOver = 3,
			kState_GameOver = 4,
		};

		CLightCycleMPRules();
		~CLightCycleMPRules();

		static CLightCycleMPRules* Instance() { return s_pInstance; }

		void	Init(const LightCycleMPGameOptions& options, uint32 nNumMaps);
		void	OnLevelStart();
		void	OnLevelEnd();
		void	Update();

		void	OnPlayerAdded(CPlayerObj* pPlayer);
		void	OnClientExit(HCLIENT hClient);
		// The client left the server. A world change keeps the team of the client.
		void	OnClientRemoved(HCLIENT hClient);
		void	OnClientLoaded(CPlayerObj* pPlayer);
		bool	OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg);
		void	SetCycleColor(HCLIENT hClient, const char* szColor);

		// The cycle of pVictim crashed. pKiller is the owner of the trail that it hit, or NULL for a wall.
		// bBoth: the two cycles crashed into each other.
		void	OnCycleCrash(CPlayerObj* pVictim, CPlayerObj* pKiller, bool bBoth);

		// The start point that the rules chose for the next respawn of the player, or NULL.
		GameStartPoint*	TakeStartPoint(CPlayerObj* pPlayer);
		void	MoveToSpectatorPoint(CPlayerObj* pPlayer) const;

		bool	IsRacer(const CPlayerObj* pPlayer) const { return FindRacer(pPlayer) >= 0; }
		int		GetTeamOfClient(uint32 nClientId) const;
		State	GetState() const { return m_eState; }
		// Retail +0x88: a bit for each kLCPowerup type that the host allows.
		uint32	GetAllowedPowerups() const { return m_Options.nPowerups; }

		// Test bot state.
		void	WriteState(char* szBuf, uint32 nBufLen) const;

	private :

		// Retail player stats +0x3194: the race values (cleared at each race) and the game values.
		struct Racer
		{
			CPlayerObj*	pPlayer;
			uint32		nClientId;
			bool		bDerezzed;
			int16		nRaceScore;
			int16		nKills;
			int16		nSelfKills;
		};

		struct ClientInfo
		{
			uint32	nClientId;
			int		nTeam;
			bool	bWaiting;		// Retail list +0x28: waits for a free racer slot.
			bool	bSpectator;		// Retail list +0x20: watches without a team.
			int16	nScore;
			int16	nKills;
			int16	nSelfKills;
			int16	nRaceWins;
			uint8	nPingStrikes;
			std::string	sCycleColor;
		};

		struct Team
		{
			int16	nScore;
			int16	nRaceWins;
			bool	bEliminated;
		};

		int			FindRacer(const CPlayerObj* pPlayer) const;
		ClientInfo*	FindClient(uint32 nClientId);
		const ClientInfo* FindClient(uint32 nClientId) const;
		ClientInfo&	GetClient(uint32 nClientId);
		int			GetTeamOfPlayer(const CPlayerObj* pPlayer) const;
		bool		HasTeam(uint32 nClientId) const;

		void		AddToGame(CPlayerObj* pPlayer);
		bool		AddRacer(CPlayerObj* pPlayer, bool bRespawn);
		void		RemoveRacer(int nSlot);
		void		MakeSpectator(CPlayerObj* pPlayer);
		void		MakeWaiting(CPlayerObj* pPlayer);
		void		ChangeTeam(uint32 nClientId, int nTeam);

		void		RequestSkip(uint32 nClientId);
		void		StartCountdown();
		void		SetupRace();
		void		StartRace();
		void		EndRace(int nWinnerTeam);
		void		EndGame(uint8 nReason);
		void		ResetScores();
		void		RestartGame();
		void		CheckPoints(int nTeam, bool& bGameOver);

		void		StartCycle(CPlayerObj* pPlayer);
		void		EndCycle(CPlayerObj* pPlayer);
		void		UpdateScores(CPlayerObj* pPlayer) const;
		void	SendRecord(uint32 nClientId, HCLIENT hClient) const;

		float		GetElapsedGameTime() const;
		float		GetNow() const;

		void		SendGameSettings(HCLIENT hClient) const;
		void		SendState(HCLIENT hClient) const;
		void		SendRaceResult() const;
		void		SendGameResult() const;
		void		SendTeams(HCLIENT hClient) const;
		void		SendTeamUpdate(int nTeam, HCLIENT hClient) const;
		void		SendSpectator(CPlayerObj* pPlayer, bool bOn) const;

		static CLightCycleMPRules* s_pInstance;

		LightCycleMPGameOptions	m_Options;
		uint32		m_nNumMaps;
		int			m_nNumTeams;

		Racer		m_aRacers[kMaxRacers];
		uint8		m_nNumRacers;			// Retail +0x6c.
		uint8		m_nRacersAlive;			// Retail +0xa0.

		std::vector<ClientInfo>	m_lstClients;
		Team		m_aTeams[kSpectatorTeam];

		State		m_eState;
		float		m_fStateStart;			// Retail +0x3c.
		float		m_fStateWait;			// Retail +0x40.
		uint8		m_nRace;				// Retail +0x38, from 1.
		float		m_fGameStart;			// Retail +0x50.
		bool		m_bGameTimeStarted;		// Retail +0x8f.
		uint8		m_nWarning;				// Retail +0x90: the next time warning in seconds (30, 15, 5, 0).
		int			m_nRaceWinner;			// Retail +0x8d.
		uint8		m_nTiedTeams;			// Retail +0x8e.
		uint8		m_nEndReason;			// Retail +0x8c: 0 races, 1 points, 2 time.
		float		m_fLastPingCheck;		// Retail +0xa8.

		std::vector<GameStartPoint*>	m_lstTakenPoints;
		std::vector<uint32>	m_lstSkipClients;	// Retail +0x24.
};

#endif // __LIGHT_CYCLE_MP_RULES_H__
