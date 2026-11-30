// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectilePrankster.cpp
//
// PURPOSE : The projectile of the Prankster Bit
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "ProjectilePrankster.h"

BEGIN_CLASS(CProjectilePrankster)
END_CLASS_DEFAULT_FLAGS(CProjectilePrankster, CProjectile, NULL, NULL, CF_HIDDEN)

LTBOOL CProjectilePrankster::Setup( CWeapon const* pWeapon, WeaponFireInfo const& info )
{
	static bool s_bLogged = false;
	if ( !s_bLogged )
	{
		s_bLogged = true;
		g_pLTServer->CPrint( "CProjectilePrankster: the target search, stasis and implosion of the retail bit are not ported. The bit does its ammo damage where it hits." );
	}
	return CProjectile::Setup( pWeapon, info );
}
