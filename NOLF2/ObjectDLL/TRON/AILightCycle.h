// ----------------------------------------------------------------------- //
//
// MODULE  : AILightCycle.h
//
// PURPOSE : A light cycle that the computer rides (retail class AILightCycle)
//
// ----------------------------------------------------------------------- //

#ifndef __AI_LIGHT_CYCLE_H__
#define __AI_LIGHT_CYCLE_H__

#include "GameBase.h"
#include "LightCycleMgr.h"
#include "LightCycleButeMgr.h"
#include "LightCycleSpeed.h"
#include <string>

class AILightCycle : public GameBase, public ILightCycleRider
{
	public :

		AILightCycle();
		virtual ~AILightCycle();

		virtual void OnLightCycleCrash(const LTVector& vPoint);
		virtual bool AbsorbTrailHit();

		void	GivePowerup(uint8 nType);

	protected :

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

		enum Behavior { kBehavior_Wander, kBehavior_Aggressive, kBehavior_Avoid };

		void		ReadProp(ObjectCreateStruct *pStruct);
		void		InitialUpdate();
		void		Update();
		void		Start();

		float		GetBaseSpeed() const;
		LTVector	GetDir(int nHeading) const;
		void		SetHeading(int nHeading);

		// Distance to the first wall or trail in a direction, up to fMaxDist.
		float		FreeDistance(const LTVector& vPos, int nHeading, float fMaxDist) const;

		bool		ChooseTurn(float fNow, float fLookAhead, int& nNewHeading);
		HOBJECT		FindPlayerCycle(LTVector& vPlayerPos, LTVector& vPlayerDir) const;
		void		DoCrash(const LTVector& vPoint);
		void		Save(ILTMessage_Write *pMsg);
		void		Load(ILTMessage_Read *pMsg);

		uint8				m_nColorId;
		bool				m_bColorValid;
		LIGHTCYCLE_SPEEDS	m_Speeds;
		const LIGHTCYCLE_TYPE*	m_pType;
		Behavior			m_eBehavior;
		std::string			m_sCrashCmd;
		std::string			m_sRemoveCmd;
		std::string			m_sRezInFXDoneCmd;
		bool				m_bStartPaused;
		bool				m_bRunning;
		bool				m_bPaused;
		bool				m_bCrashed;
		int					m_nHeading;			// 0 +Z, 1 +X, 2 -Z, 3 -X
		CLightCycleSpeed	m_Speed;
		float				m_fLastTurnTime;
		float				m_fNextWanderTurn;
		float				m_fRemoveTime;
		float				m_fRezInDoneTime;
		bool				m_bShield;
};

#endif // __AI_LIGHT_CYCLE_H__
