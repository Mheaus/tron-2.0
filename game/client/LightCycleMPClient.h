// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleMPClient.h
//
// PURPOSE : The client side of the multiplayer light cycle messages (retail game type 7).
//
// ----------------------------------------------------------------------- //

// Retail CSHELL reads message 200 of game type 7 in 0x100172a0 (routing at 0x100afce2).

#ifndef __LIGHT_CYCLE_MP_CLIENT_H__
#define __LIGHT_CYCLE_MP_CLIENT_H__

#include "ltbasedefs.h"
#include <map>
#include <string>

class ILTMessage_Read;

class CLightCycleMPClient
{
	public :

		enum
		{
			kSpectatorTeam = 16,
			kNoTeam = 255,
		};

		static CLightCycleMPClient& Instance();

		void	Clear();
		void	OnMessage(ILTMessage_Read* pMsg);
		// A player with a team asks the server to skip the countdown or the pause.
		void	RequestSkip() const;

		int		GetTeamOfClient(uint32 nClientId) const;
		std::string	GetTeamName(int nTeam) const;
		uint8	GetNumTeams() const { return m_nNumTeams; }
		uint8	GetMaxTeamSize() const { return m_nMaxTeamSize; }
		uint32	GetTeamRevision() const { return m_nTeamRevision; }
		// The client has a place in the race that starts after the countdown.
		bool	IsWaitingForStart() const { return m_bCountdown && m_bRacerReady; }
		uint8	GetRace() const { return m_nRace; }

	private :

		CLightCycleMPClient();

		void		SendCycleColor() const;
		int			GetLocalTeam() const;
		void		PlayResult(bool bWon) const;
		void		ShowLine(const char* szText) const;
		void		ShowCentre(const char* szText) const;

		std::map<uint32, int>	m_mapTeams;
		uint8		m_nNumTeams;
		uint8		m_nMaxTeamSize;
		uint32		m_nTeamRevision;
		bool		m_bCountdown;		// Retail +0x00 is 1.
		bool		m_bRacerReady;		// Retail +0x1f.
		bool		m_bRacing;			// Retail +0x00 is 2.
		uint8		m_nRace;
};

#endif // __LIGHT_CYCLE_MP_CLIENT_H__
