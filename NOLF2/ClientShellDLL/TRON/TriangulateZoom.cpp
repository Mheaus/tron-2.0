// ----------------------------------------------------------------------- //
//
// MODULE  : TriangulateZoom.cpp
//
// PURPOSE : Zoom of the retail Triangulate subroutine (CTronPlayerMgr)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronPlayerMgr.h"
#include "SubroutineMgr.h"
#include "ClientSoundMgr.h"
#include "CommandIDs.h"

namespace
{
	bool DebugLog()
	{
		static const bool s_bLog = getenv( "LT_DEBUG_UTILITY" ) != LTNULL;
		return s_bLog;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::HandleTriangulateZoom()
//
//	PURPOSE:	Retail 0x100a3d30: with Triangulate installed, zoom in steps
//				through version + 1 levels and then back to 0; zoom out
//				goes one level back. The FOV of the levels 1..3 is 20, 7
//				and 2 degrees, as FOVZoomTriangulate1-3 of LAYOUT.TXT.
//
// ----------------------------------------------------------------------- //

bool CTronPlayerMgr::HandleTriangulateZoom(int command)
{
	const PlayerSubroutine *pSub = g_pSubroutineMgr ? g_pSubroutineMgr->FindInstalledSubroutine( "Triangulate" ) : LTNULL;
	if ( !pSub )
	{
		return false;
	}
	if ( m_bZooming )
	{
		return true;
	}

	const int nLevels = (int)pSub->eVersion + 1;
	const int nOld = m_nZoomView;
	if ( command == COMMAND_ID_ZOOM_IN )
	{
		m_nZoomView = ( nOld + 1 ) % ( nLevels + 1 );
	}
	else if ( nOld > 0 )
	{
		m_nZoomView = nOld - 1;
	}

	if ( m_nZoomView > nOld )
	{
		m_bZooming = LTTRUE;
		m_bZoomingIn = LTTRUE;
		if ( nOld == 0 )
		{
			BeginZoom();
		}
		g_pClientSoundMgr->PlaySoundLocal( "lolzoomin", SOUNDPRIORITY_MISC_MEDIUM );
	}
	else if ( m_nZoomView < nOld )
	{
		m_bZooming = LTTRUE;
		m_bZoomingIn = LTFALSE;
		g_pClientSoundMgr->PlaySoundLocal( "lolzoomout", SOUNDPRIORITY_MISC_MEDIUM );
	}
	if ( DebugLog() )
	{
		g_pLTClient->CPrint( "LTUTIL triangulate zoom %d -> %d (levels %d, corrupt %d)", nOld, m_nZoomView, nLevels,
			(int)( pSub->eState == SUBSTATE_CORRUPT ) );
	}
	return true;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::GetCameraSwayScales()
//
//	PURPOSE:	Retail 0x100a4a4f: Triangulate scales the zoom sway by
//				SwayAmountMultiplier and its speed by SwaySpeedMultiplier.
//
// ----------------------------------------------------------------------- //

void CTronPlayerMgr::GetCameraSwayScales(float &fAmount, float &fSpeed)
{
	fAmount = 1.0f;
	fSpeed = 1.0f;
	if ( !g_pSubroutineMgr || !g_pSubroutineMgr->FindInstalledSubroutine( "Triangulate" ) )
	{
		return;
	}
	fAmount = g_pSubroutineMgr->GetInstalledSubroutineValue( "Triangulate", "SwayAmountMultiplier", 1.0f );
	fSpeed = g_pSubroutineMgr->GetInstalledSubroutineValue( "Triangulate", "SwaySpeedMultiplier", 1.0f );
}
