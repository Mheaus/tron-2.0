// ----------------------------------------------------------------------- //
//
// MODULE  : UtilitySubroutines.cpp
//
// PURPOSE : Client effects of the retail utility subroutines
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "UtilitySubroutines.h"
#include "SubroutineMgr.h"
#include "MsgIDs.h"

namespace
{
	bool	s_bDirty = true;
	HOBJECT	s_hSentTo = LTNULL;

	bool DebugLog()
	{
		static const bool s_bLog = getenv( "LT_DEBUG_UTILITY" ) != LTNULL;
		return s_bLog;
	}

	void SendState( HOBJECT hPlayer, const TronSubroutine *pRecord )
	{
		const PlayerSubroutine *pSub = g_pSubroutineMgr->FindInstalledSubroutine( pRecord->szName );
		const bool bActive = ( pSub != LTNULL );
		const bool bCorrupt = bActive && ( pSub->eState == SUBSTATE_CORRUPT );
		const uint8 nVersion = bActive ? (uint8)pSub->eVersion : (uint8)VERSION_ALPHA;

		CAutoMessage cMsg;
		cMsg.Writeuint8( MID_OBJECT_MESSAGE );
		cMsg.WriteObject( hPlayer );
		cMsg.Writeuint32( MID_UTILITY_SUBROUTINE );
		cMsg.WriteString( pRecord->szName );
		cMsg.Writebool( bActive );
		cMsg.Writebool( bCorrupt );
		cMsg.Writeuint8( nVersion );
		g_pLTClient->SendToServer( cMsg.Read(), MESSAGE_GUARANTEED );

		if ( DebugLog() && bActive )
		{
			g_pLTClient->CPrint( "LTUTIL send %s active=1 corrupt=%d version=%d", pRecord->szName, (int)bCorrupt, (int)nVersion );
		}
	}
}

bool UtilitySubroutines::IsInstalled( const char *pszName )
{
	return g_pSubroutineMgr && g_pSubroutineMgr->FindInstalledSubroutine( pszName ) != LTNULL;
}

bool UtilitySubroutines::GetValue( const char *pszName, const char *pszKey, float &fValue )
{
	if ( !IsInstalled( pszName ) )
	{
		return false;
	}
	fValue = g_pSubroutineMgr->GetInstalledSubroutineValue( pszName, pszKey, fValue );
	return true;
}

float UtilitySubroutines::GetWeaponEnergyUseMultiplier( bool bPlayerPrimitive )
{
	float fTotal = 0.0f;
	float fValue = 0.0f;
	if ( GetValue( "MegaHurtz", "EnergyUseMultiplier", fValue ) )
	{
		fTotal += fValue;
	}
	fValue = 0.0f;
	if ( GetValue( "Corrode", "EnergyUseMultiplier", fValue ) )
	{
		fTotal += fValue;
	}
	fValue = 0.0f;
	if ( bPlayerPrimitive && GetValue( "Primitive_charge", "EnergyUseMultiplier", fValue ) )
	{
		fTotal += fValue;
	}
	return fTotal;
}

int UtilitySubroutines::ScaleFootstepVolume( int nVolume )
{
	float fScalar = 1.0f;
	if ( !GetValue( "Fuzzy_signature", "AISoundVolumeScalar", fScalar ) )
	{
		return nVolume;
	}
	const int nScaled = (int)( (float)nVolume * fScalar + 0.5f );
	if ( DebugLog() )
	{
		g_pLTClient->CPrint( "LTUTIL footstep volume %d -> %d", nVolume, nScaled );
	}
	return nScaled;
}

void UtilitySubroutines::MarkDirty()
{
	s_bDirty = true;
}

void UtilitySubroutines::Update()
{
	HOBJECT hPlayer = g_pLTClient->GetClientObject();
	if ( !hPlayer || !g_pSubroutineMgr )
	{
		return;
	}
	if ( !s_bDirty && hPlayer == s_hSentTo )
	{
		return;
	}
	s_bDirty = false;
	s_hSentTo = hPlayer;

	for ( uint16 i = 0; i < g_pSubroutineMgr->GetNumSubroutines(); ++i )
	{
		const TronSubroutine *pRecord = g_pSubroutineMgr->GetSubroutineByIndex( i );
		if ( pRecord && pRecord->eFunction == FUNCTION_UTILITY )
		{
			SendState( hPlayer, pRecord );
		}
	}
}
