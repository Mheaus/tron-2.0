
#ifndef  _ClientWeaponNone_h_INCLUDED_
#define  _ClientWeaponNone_h_INCLUDED_

#include "ClientWeaponBase.h"
#include "PlayerStats.h"

//
// This class is a class that represents having
// NO weapon, and nothing visibile to the viewer.
// It may seem odd to derive a class that has
// LESS functionality than the base class, but
// the CCLientWeapon didn't have the opportunity
// to be reduced enough to make it a generic
// base class.  TODO: make ClientWeapon more
// a generic base class and move things out into
// their own derived classes (gadgets, for
// example, would _love_ to be moved into their
// own class).


class CClientWeaponNone : public IClientWeaponBase
{
public:
	virtual ~CClientWeaponNone() {}

	// The base class claims every model key. With no weapon, the keys of other models must reach their objects.
	virtual bool  OnModelKey( HLOCALOBJ hObj, ArgList* pArgs ) { return false; }

	// Retail CSHELL.DLL 0x100988d0: the player stats get the NoWeapon id. Without it, they keep the
	// confiscated weapon and the HUD weapon box shows its icon.
	virtual void  ChangeAmmoImmediate( uint8 nNewAmmoId, int nAmmoAmount = -1, bool bForce = false )
	{
		g_pPlayerStats->UpdateAmmo( GetWeaponId(), GetAmmoId(), (uint32)-1, LTFALSE, LTTRUE );
		g_pPlayerStats->UpdatePlayerWeapon( GetWeaponId(), GetAmmoId() );
	}
};

#endif //_ClientWeaponNone_h_INCLUDED_