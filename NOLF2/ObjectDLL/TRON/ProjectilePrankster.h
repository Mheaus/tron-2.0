// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectilePrankster.h
//
// PURPOSE : The projectile of the Prankster Bit (retail CProjectilePrankster)
//
// ----------------------------------------------------------------------- //

#ifndef __PROJECTILE_PRANKSTER_H__
#define __PROJECTILE_PRANKSTER_H__

#include "Projectile.h"

// Retail OBJECT.LTO vtable 0x10290974. The bit finds targets after
// TimeToAcquireTargets, holds them in stasis and makes them implode
// (PRANKSTERCLASSDATA). This port flies the bit as a plain projectile: it
// does the damage of its ammo where it hits.
class CProjectilePrankster : public CProjectile
{
	public :

		virtual LTBOOL	Setup( CWeapon const* pWeapon, WeaponFireInfo const& info );
};

#endif // __PROJECTILE_PRANKSTER_H__
