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

// Retail 0x1001ba50. Retail also has a W_BEGIN_FIRING case, but the port client
// never uses that state.
float CClientWeaponSequencerDisc::GetEnergyCost() const
{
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
bool CClientWeaponSequencerDisc::IsFireBlockedByEnergy() const
{
	if ( HasEnoughEnergy() && HasDiscToThrow() )
	{
		return false;
	}

	switch ( GetState() )
	{
		case W_FIRED:
		case W_SWAT_DEFENSE:
		case W_RELOADING:
		case W_FIRING_NOAMMO:
			return false;
		default:
			return !IsDiscAway();
	}
}
