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

		// A zone overrides the turbo curse, the curse the turbo, and the turbo the keys and the walls.
		// fWallRate is the share of MaxWallAccelRate near a wall (WallRate).
		float	Update(float fFrameTime, bool bAccel, bool bBrake, float fWallRate, LightCycleZone eZone);

		// Retail 1.0 OBJECT.LTO 0x100bcd10 and CSHELL 0x100ff520: a wall gap less than MaxWallDist gives
		// 1 - (gap - 1) / (MaxWallDist - 1) of MaxWallAccelRate. A negative gap is no wall.
		static float WallRate(int nGap, float fMaxWallDist);

		// Retail OBJECT.LTO 0x100b38ff: a turn cuts TurnSpeedLossPercent of the speed above
		// MinSpeed. A cycle under a Turbo Curse or in a zone keeps its speed.
		void	OnTurn();

		// The turbo powerup: MaxTurboSpeed at TurboAccelRate for fDuration seconds.
		// A turbo stops a turbo curse, as retail (OBJECT.LTO 0x100bd027).
		void	StartTurbo(float fDuration) { m_fTurboLeft = fDuration; m_fCurseLeft = 0.0f; }
		void	StartTurboCurse(float fDuration) { m_fCurseLeft = fDuration; }
		void	StopTurbo() { m_fTurboLeft = 0.0f; }
		bool	IsTurbo() const { return m_fTurboLeft > 0.0f; }
		bool	IsTurboCursed() const { return m_fCurseLeft > 0.0f; }

		float	GetSpeed() const { return m_fSpeed; }
		// For the forecasts of the test bot: the speed is normal speed + wall add - turn sub + zone add.
		float	GetWallAdd() const { return m_eZone == kLightCycleZone_None ? LTMAX(0.0f, m_fSpeed - NormalSpeed()) : 0.0f; }
		float	GetTurnSub() const { return m_eZone == kLightCycleZone_None ? LTMAX(0.0f, NormalSpeed() - m_fSpeed) : 0.0f; }
		float	GetZoneAdd() const { return m_eZone == kLightCycleZone_None ? 0.0f : m_fSpeed - NormalSpeed(); }
		LightCycleZone	GetZone() const { return m_eZone; }

	private :

		float	NormalSpeed() const { return m_Values.fBaseSpeed + (m_bAccel ? m_Values.fMaxManualSpeedAdd : 0.0f); }

		LIGHTCYCLE_SPEEDS	m_Values;
		float				m_fTurboLeft;
		float				m_fCurseLeft;
		float				m_fSpeed;
		LightCycleZone		m_eZone;
		bool				m_bAccel;	// the accelerator in the last step
};

#endif // __LIGHT_CYCLE_SPEED_H__
