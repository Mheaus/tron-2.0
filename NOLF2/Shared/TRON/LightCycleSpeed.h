// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleSpeed.h
//
// PURPOSE : Speed of a light cycle from the values of LightCycles.txt
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_SPEED_H__
#define __LIGHT_CYCLE_SPEED_H__

#include "LightCycleButeMgr.h"

class ILTCSBase;

enum LightCycleZone
{
	kLightCycleZone_None = 0,
	kLightCycleZone_Speed,
	kLightCycleZone_Slow,
};

// Returns the zone volume that holds a point.
LightCycleZone GetLightCycleZone(ILTCSBase* pBase, const LTVector& vPoint);

class CLightCycleSpeed
{
	public :

		CLightCycleSpeed();

		void	Init(const LIGHTCYCLE_SPEEDS& speeds);
		const LIGHTCYCLE_SPEEDS& GetValues() const { return m_Values; }
		void	SetBaseSpeed(float fBase) { m_Values.fBaseSpeed = fBase; }

		// LightCycles.txt: a zone overrides the other speeds; manual accel, wall accel and brake add together.
		float	Update(float fFrameTime, bool bAccel, bool bBrake, bool bNearWall, LightCycleZone eZone);

		// A turn costs a part of the speed above the base speed.
		void	OnTurn();

		// The turbo powerup: MaxTurboSpeed at TurboAccelRate for fDuration seconds.
		void	StartTurbo(float fDuration) { m_fTurboLeft = fDuration; }
		bool	IsTurbo() const { return m_fTurboLeft > 0.0f; }

		float	GetSpeed() const { return m_fSpeed; }

	private :

		LIGHTCYCLE_SPEEDS	m_Values;
		float				m_fManualAdd;
		float				m_fWallAdd;
		float				m_fBrakeSub;
		float				m_fZoneAdd;
		float				m_fTurboAdd;
		float				m_fTurboLeft;
		float				m_fSpeed;
};

#endif // __LIGHT_CYCLE_SPEED_H__
