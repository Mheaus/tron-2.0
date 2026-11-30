// ----------------------------------------------------------------------- //
//
// MODULE  : LightCyclePlayer.h
//
// PURPOSE : The light cycle of the player: the level commands
//           STARTLIGHTCYCLE, STARTSUPERCYCLE, ENDLIGHTCYCLE, RACETRIGGER,
//           RACETRIGGERNO and the race reset after a crash
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_PLAYER_H__
#define __LIGHT_CYCLE_PLAYER_H__

#include "LightCycleMgr.h"
#include "ParsedMsg.h"
#include <string>

class CTronPlayerObj;

class CLightCyclePlayer : public ILightCycleRider
{
	public :

		CLightCyclePlayer();
		~CLightCyclePlayer();

		void	Init(CTronPlayerObj* pPlayer) { m_pPlayer = pPlayer; }

		// Returns true if the message is a light cycle command. As retail, the start and the end wait for Update.
		bool	OnTrigger(const CParsedMsg& cMsg);

		// Does the pending end, then the pending start.
		void	Update();

		bool	IsRiding() const { return m_bRiding; }

		void	Save(ILTMessage_Write* pMsg);
		void	Load(ILTMessage_Read* pMsg);

		// Sends the state to the client after a load.
		void	SendToClient();

		virtual void OnLightCycleCrash(const LTVector& vPoint);
		virtual void OnLightCycleRaceReply(bool bRetry);

	private :

		void	Start(bool bSuper);
		void	End();
		void	SendRaceSkip();

		CTronPlayerObj*	m_pPlayer;
		bool		m_bPendingStart;
		bool		m_bPendingSuper;
		bool		m_bPendingEnd;
		bool		m_bRiding;
		bool		m_bSuper;
		std::string	m_sRaceTrigger;
		std::string	m_sRaceTriggerNo;
};

#endif // __LIGHT_CYCLE_PLAYER_H__
