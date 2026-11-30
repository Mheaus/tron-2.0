#ifndef __PROJECTILE_BALL_H__
#define __PROJECTILE_BALL_H__

#include "ProjectileTypes.h"

struct BALLCLASSDATA;
struct CORRUPTICDIMSCLASSDATA;


class CProjectileBall : public CGrenade
{
	public :

		virtual LTBOOL	Setup( CWeapon const* pWeapon, WeaponFireInfo const& info );
};

// Flies along a line at a constant speed and jumps at random inside a cylinder
// around the line. The line can turn toward the target (homing).
class CCorrupticDims : public CProjectile
{
	public :

		CCorrupticDims();

		virtual LTBOOL	Setup( CWeapon const* pWeapon, WeaponFireInfo const& info );

	protected :

		uint32 EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData );

		virtual void Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags );
		virtual void Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags );

	private :

		CORRUPTICDIMSCLASSDATA const* GetClassData() const;
		void UpdateFlight();

		LTVector	m_vLinePos;
		LTVector	m_vLineDir;
		LTVector	m_vOffset;
		LTFLOAT		m_fLastUpdateTime;
		LTObjRef	m_hTarget;
		// RandomnessMultiplier of the subroutine of the shot (retail 0x10035580, 0x1003d900).
		// Not saved: a loaded projectile uses the class data values.
		LTFLOAT		m_fRandomnessMultiplier;
};

class CProjectileBallLauncher : public CCorrupticDims
{
};

class CProjectileDrunkenDims : public CCorrupticDims
{
};

#endif // __PROJECTILE_BALL_H__
