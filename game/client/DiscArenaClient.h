// ----------------------------------------------------------------------- //
//
// MODULE  : DiscArenaClient.h
//
// PURPOSE : The client side of the retail Disc Arena and Disc Tournament messages.
//
// ----------------------------------------------------------------------- //

// Retail CSHELL keeps this state in the arena manager at 0x10239460 and reads message 200 in 0x1000da80.
// The HUD (CHUDDiscMatches, CHUDDiscScores) reads the state with the accessors below.

#ifndef __DISC_ARENA_CLIENT_H__
#define __DISC_ARENA_CLIENT_H__

#include "ltbasedefs.h"
#include <map>
#include <set>
#include <string>
#include <vector>

class ILTMessage_Read;

class CDiscArenaClient
{
	public :

		struct MatchInfo
		{
			uint8	nTeam[2];
			uint8	nScore[2];
			uint8	nArena;
			uint8	nPointsPerMatch;
			bool	bTournament;
			int8	nRound;
			int8	nRounds;
			float	fEndTime;
		};

		enum
		{
			kNoTeam = 16,
		};

		static CDiscArenaClient& Instance();

		void	Clear();
		void	OnMessage(ILTMessage_Read* pMsg);

		const std::vector<MatchInfo>&	GetMatches() const { return m_lstMatches; }
		int		GetTeamOfClient(uint32 nClientId) const;
		std::string	GetTeamName(int nTeam) const;
		uint8	GetNumTeams() const { return m_nNumTeams; }
		uint8	GetMaxTeamSize() const { return m_nMaxTeamSize; }
		uint32	GetTeamRevision() const { return m_nTeamRevision; }
		int		GetLocalTeam() const;
		float	GetGameEndTime() const { return m_fGameEndTime; }
		bool	IsCombatant() const { return m_bCombatant; }
		uint8	GetAirControl() const { return m_nAirControl; }
		// Sub 0 and sub 8: the match wins to win a Disc Arena game, or the round count of a tournament.
		uint8	GetLimit() const { return m_nPhase; }
		bool	IsEliminated(int nTeam) const { return m_setEliminated.count(nTeam) != 0; }

	private :

		CDiscArenaClient();

		bool		IsLocalTeamIn(const MatchInfo& match) const;
		MatchInfo*	FindMatchOfTeam(int nTeam);
		void		ShowLine(const char* szText) const;
		void		ShowCentre(const char* szText) const;

		std::vector<MatchInfo>		m_lstMatches;
		std::map<uint32, int>		m_mapTeams;
		std::set<int>				m_setEliminated;
		uint8		m_nNumTeams;
		uint8		m_nMaxTeamSize;
		uint32		m_nTeamRevision;
		float						m_fGameEndTime;
		bool						m_bCombatant;
		uint8						m_nAirControl;
		uint8						m_nPhase;
};

#endif // __DISC_ARENA_CLIENT_H__
