// ----------------------------------------------------------------------- //
//
// MODULE  : TronClientTeams.h
//
// PURPOSE : Client team records of message 122, and the Derez and Team Derez messages
//
// ----------------------------------------------------------------------- //

// Retail client team manager (CSHELL InterfaceMgr +0xe40c) and client Derez object (0x10239500). Message 122 fills the
// records in all team games (0x100be8e0). In Derez and Team Derez (game types 4 and 8) the Derez handler (0x10010280)
// also gives the team table (sub 0x50), the team of each client (sub 0x51) and the events of the game.

#ifndef __TRON_CLIENT_TEAMS_H__
#define __TRON_CLIENT_TEAMS_H__

#include "TronTeamRecord.h"
#include <map>
#include <string>

class CTronClientTeams
{
public:
	static CTronClientTeams& Instance();

	void	Clear();
	void	OnTeamUpdate(ILTMessage_Read* pMsg);
	void	OnDerezMessage(ILTMessage_Read* pMsg);

	// Sub 0x53 of message 200 in the three retail games: the ping of the player is above the limit of the host.
	static void	ShowPingRefusal(ILTMessage_Read* pMsg);
	// The announcer says a line for a team: the voice file nFirstLine + the team. Only in games with teams of more than
	// one player. The recordings of two teams next to each other (nSwapped and nSwapped + 1) are exchanged. Returns
	// false when there is no line.
	static bool	SayTeamLine(int nFirstLine, int nTeam, int nMaxTeamSize, int nSwapped);
	static void	SayLine(int nLine);
	// The lines of the announcer that need no team.
	enum { kLineGo = 20980, kLineThreeSeconds = 21013 };

	const TronTeamRecord&	GetTeam(int nTeam) const { return m_aTeams[nTeam < 0 || nTeam >= TronTeamRecord::kNumTeams ? TronTeamRecord::kSpectatorTeam : nTeam]; }
	uint32	GetRevision() const { return m_nRevision; }

	// Team Derez.
	uint8	GetTeamA() const { return m_nTeamA; }
	uint8	GetTeamB() const { return m_nTeamB; }
	int		GetTeamOfClient(uint32 nClientId) const;
	std::string	GetTeamName(int nTeam) const;
	// Retail 0x100f1410: a team of a game with teams of one player has the name of its player.
	std::string	GetTeamName(int nTeam, int nMaxTeamSize, const std::map<uint32, int>& mapTeams) const;
	// The team names of the host (0x50 strings, client team manager +0x338 and +0x344). Empty for other teams.
	const std::string&	GetHostTeamName(int nTeam) const;
	int		GetRoundsWon(int nTeam) const { return (nTeam >= 0 && nTeam < TronTeamRecord::kNumTeams) ? m_aRoundsWon[nTeam] : 0; }
	int		GetRoundsPlayed() const { return m_nRoundsPlayed; }
	// Derez: the rounds that a player won.
	int		GetPlayerRoundsWon(uint32 nClientId) const;
	// Light cycles: the scores of a player.
	TronCycleRecord	GetCycleRecord(uint32 nClientId) const;
	// Retail client shell 0x100a2d30, slot OnExitWorld: the round wins count the games of one world.
	void	OnExitWorld();

private:
	CTronClientTeams();
	void	OnSettings(ILTMessage_Read* pMsg);
	void	OnRoundEnd(ILTMessage_Read* pMsg);
	std::string	AddRoundWin(int nIndex);
	void	OnCountdown(ILTMessage_Read* pMsg);
	void	OnGameStart(ILTMessage_Read* pMsg);
	void	HoldBoard(bool bHold);
	void	ShowLine(const char* szText) const;

	TronTeamRecord	m_aTeams[TronTeamRecord::kNumTeams];
	uint8			m_nNumTeams;
	uint8			m_nMaxTeamSize;
	uint8			m_nTeamA;
	uint8			m_nTeamB;
	std::string		m_sNameA;
	std::string		m_sNameB;
	uint32			m_nRevision;
	int				m_aRoundsWon[TronTeamRecord::kNumTeams];
	int				m_nRoundsPlayed;
	std::map<uint32, int>	m_mapPlayerRoundsWon;
	std::map<uint32, TronCycleRecord>	m_mapCycleRecords;
	bool			m_bBoardHeld;
};

#endif // __TRON_CLIENT_TEAMS_H__
