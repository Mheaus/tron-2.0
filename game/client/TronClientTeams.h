// ----------------------------------------------------------------------- //
//
// MODULE  : TronClientTeams.h
//
// PURPOSE : Client team records of message 122, and the Team Derez team table
//
// ----------------------------------------------------------------------- //

// Retail client team manager (CSHELL InterfaceMgr +0xe40c). Message 122 fills the records in all team games
// (0x100be8e0). In Team Derez (game type 8) the Derez handler (0x10010280) also gives the team table (sub 0x50)
// and the team of each client (sub 0x51).

#ifndef __TRON_CLIENT_TEAMS_H__
#define __TRON_CLIENT_TEAMS_H__

#include "TronTeamRecord.h"
#include <string>

class CTronClientTeams
{
public:
	static CTronClientTeams& Instance();

	void	Clear();
	void	OnTeamUpdate(ILTMessage_Read* pMsg);
	void	OnDerezMessage(ILTMessage_Read* pMsg);

	const TronTeamRecord&	GetTeam(int nTeam) const { return m_aTeams[nTeam < 0 || nTeam >= TronTeamRecord::kNumTeams ? TronTeamRecord::kSpectatorTeam : nTeam]; }
	uint32	GetRevision() const { return m_nRevision; }

	// Team Derez.
	uint8	GetTeamA() const { return m_nTeamA; }
	uint8	GetTeamB() const { return m_nTeamB; }
	int		GetTeamOfClient(uint32 nClientId) const;
	std::string	GetTeamName(int nTeam) const;
	// The team names of the host (0x50 strings, client team manager +0x338 and +0x344). Empty for other teams.
	const std::string&	GetHostTeamName(int nTeam) const;
	int		GetRoundsWon(int nTeam) const { return (nTeam >= 0 && nTeam < TronTeamRecord::kNumTeams) ? m_aRoundsWon[nTeam] : 0; }
	int		GetRoundsPlayed() const { return m_nRoundsPlayed; }
	// Retail resets the round wins in 0x100a2d30, for a cause that is not decoded. The port resets them when the
	// client leaves the server.
	void	ResetRoundWins();

private:
	CTronClientTeams();
	void	OnRoundEnd(ILTMessage_Read* pMsg);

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
};

#endif // __TRON_CLIENT_TEAMS_H__
