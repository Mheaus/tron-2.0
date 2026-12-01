// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponSequencerDisc.cpp
//
// PURPOSE : The client weapon of the Sequencer
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponSequencerDisc.h"
#include "SubroutineMgr.h"

namespace
{
	const char* const s_szSequencer = "Sequencer";
}

// Retail 0x1001ba50. In W_FIRING, retail uses the values that it cached when the
// fire animation started, as the base cost does.
float CClientWeaponSequencerDisc::GetEnergyCost() const
{
	if ( W_FIRING == GetState() )
	{
		return CClientWeaponDisc::GetEnergyCost();
	}

	const float fCost = GetEnergyCostBeforeWeaponSubroutine();
	if ( !g_pSubroutineMgr || !g_pSubroutineMgr->FindInstalledSubroutine( s_szSequencer ) )
	{
		return fCost;
	}
	return fCost + fCost * g_pSubroutineMgr->GetInstalledSubroutineValue( s_szSequencer, "EnergyUseMultiplier", 0.0f );
}

// Retail 0x1001bb90: the ammo MaxAmount is one higher than the highest
// MaxAmmoOverride, so the player keeps MaxAmount - MaxAmmoOverride discs back.
bool CClientWeaponSequencerDisc::HasDiscToThrow() const
{
	if ( !m_pAmmo )
	{
		return false;
	}
	const int nDiscsAway = (int)( GetWeaponSubroutineValue( "MaxAmmoOverride", 1.0f ) + 0.5f );
	return g_pPlayerStats->GetAmmoCount( m_nAmmoId ) > m_pAmmo->GetMaxAmount( LTNULL ) - nDiscsAway;
}

// Retail 0x1001bc50. Unlike the base, a disc away never blocks the fire key.
// The retail state numbers 4, 6, 9 and 10 are W_SWAT_DEFENSE, W_RELOADING,
// W_DESELECT and W_AUTO_SWITCH. The port enum has other numbers.
bool CClientWeaponSequencerDisc::IsFireBlockedByEnergy() const
{
	if ( HasEnoughEnergy() && HasDiscToThrow() )
	{
		return false;
	}

	switch ( GetState() )
	{
		case W_SWAT_DEFENSE:
		case W_RELOADING:
		case W_DESELECT:
		case W_AUTO_SWITCH:
			return false;
		default:
			return !IsDiscAway();
	}
}
