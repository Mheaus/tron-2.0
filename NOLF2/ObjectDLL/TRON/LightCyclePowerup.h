// ----------------------------------------------------------------------- //
//
// MODULE  : LightCyclePowerup.h
//
// PURPOSE : Retail LightCyclePowerup: a box that gives a powerup to the
//           first light cycle that drives into it
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_POWERUP_H__
#define __LIGHT_CYCLE_POWERUP_H__

#include "GameBase.h"

class LightCyclePowerup : public GameBase
{
	public :

		LightCyclePowerup();
		virtual ~LightCyclePowerup();

	protected :

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

		void	ReadProp();
		void	Update();
		void	SetShown(bool bShown);
		void	SendShown(HCLIENT hClient);
		HOBJECT	FindRider() const;
		void	Give(HOBJECT hRider);
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		uint8		m_nType;
		float		m_fRespawnTime;		// Negative: no respawn
		LTVector	m_vDims;
		bool		m_bOn;
		bool		m_bTaken;
		bool		m_bShown;
		bool		m_bSent;
		float		m_fSendTime;
		float		m_fRespawnAt;
};

#endif // __LIGHT_CYCLE_POWERUP_H__
