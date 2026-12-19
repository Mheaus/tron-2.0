//----------------------------------------------------------------------------
//              
//	MODULE:		AIInformationVolumeMgr.cpp
//              
//	PURPOSE:	CAIInformationVolumeMgr implementation
//              
//	CREATED:	18.01.2002
//
//	(c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
//
//	COMMENTS:	-
//              
//              
//----------------------------------------------------------------------------


// Includes
#include "Stdafx.h"

#ifndef __AIINFORMATIONVOLUMEMGR_H__
#include "AIInformationVolumeMgr.h"		
#endif

#include "AIVolume.h"

// Forward declarations

// Globals

// Statics
						 
CAIInformationVolumeMgr* g_pAIInformationVolumeMgr = LTNULL;

//----------------------------------------------------------------------------
//              
//	ROUTINE:	CAIInformationVolumeMgr::~CAIInformationVolumeMgr()
//              
//	PURPOSE:	Hooks the g_ppInformationVolumeMgr up to the InformationVolumeMgr
//              
//----------------------------------------------------------------------------
CAIInformationVolumeMgr::CAIInformationVolumeMgr()
{
	g_pAIInformationVolumeMgr = this;
}

//----------------------------------------------------------------------------
//              
//	ROUTINE:	CAIInformationVolumeMgr::~CAIInformationVolumeMgr()
//              
//	PURPOSE:	Unhooks the g_pAIInformationVolumeMgr
//              
//----------------------------------------------------------------------------
CAIInformationVolumeMgr::~CAIInformationVolumeMgr()
{
	g_pAIInformationVolumeMgr = NULL;
}

//----------------------------------------------------------------------------
//              
//	ROUTINE:	CAIInformationVolumeMgr::Init()
//              
//	PURPOSE:	Inits the base class with the name of the Volumes to be used
//              
//----------------------------------------------------------------------------
void CAIInformationVolumeMgr::Init()
{
	// Retail registers AIVolumePlayerInfo beside AIInformationVolume, not under it
	// (ClassDefs 0x102e8070 and 0x102e7f60), so this list has no PlayerInfo volume.
	CAISpatialRepresentationMgr::Init( "AIInformationVolume", "AIVolumePlayerInfo" );
}

AIInformationVolume* CAIInformationVolumeMgr::FindContainingVolume(HOBJECT hObject, const LTVector& vPos, int iAxisMask, LTFLOAT fVerticalThreshhold, AISpatialRepresentation* pVolumeStart, LTBOOL bBruteForce)
{
	return (AIInformationVolume*)CAISpatialRepresentationMgr::FindContainingVolume( hObject, vPos, iAxisMask, fVerticalThreshhold, pVolumeStart, bBruteForce);
}
CAIPlayerInfoVolumeMgr* g_pAIPlayerInfoVolumeMgr = LTNULL;

CAIPlayerInfoVolumeMgr::CAIPlayerInfoVolumeMgr()
{
	g_pAIPlayerInfoVolumeMgr = this;
}

CAIPlayerInfoVolumeMgr::~CAIPlayerInfoVolumeMgr()
{
	g_pAIPlayerInfoVolumeMgr = LTNULL;
}

void CAIPlayerInfoVolumeMgr::Init()
{
	CAISpatialRepresentationMgr::Init( "AIVolumePlayerInfo" );
}

AIVolumePlayerInfo* CAIPlayerInfoVolumeMgr::FindContainingVolume(HOBJECT hObject, const LTVector& vPos, int iAxisMask, LTFLOAT fVerticalThreshhold, AISpatialRepresentation* pVolumeStart, LTBOOL bBruteForce)
{
	// Retail 0x10198920 casts the result to AIVolumePlayerInfo with dynamic_cast.
	AIInformationVolume* pVolume = (AIInformationVolume*)CAISpatialRepresentationMgr::FindContainingVolume( hObject, vPos, iAxisMask, fVerticalThreshhold, pVolumeStart, bBruteForce);
	if ( !pVolume || pVolume->GetVolumeType() != AIInformationVolume::eTypePlayerInfo )
	{
		return LTNULL;
	}

	return (AIVolumePlayerInfo*)pVolume;
}

// A save older than kSaveVersion__TronPlayerInfoVolumes has the PlayerInfo volumes
// in the InformationVolume mgr, with neighbors in that mgr.
void CAIPlayerInfoVolumeMgr::TakeVolumesFromOldSave(CAIInformationVolumeMgr* pInfoMgr)
{
	_listVolume* plstInfo = pInfoMgr->GetContainer();
	_listVolume* plstPlayerInfo = GetContainer();
	plstPlayerInfo->clear();

	_listVolume lstInfoKept;
	for (AISpatialRepresentation* pVolume : *plstInfo)
	{
		if ( !pVolume )
		{
			continue;
		}

		if ( ((AIInformationVolume*)pVolume)->GetVolumeType() == AIInformationVolume::eTypePlayerInfo )
		{
			plstPlayerInfo->push_back(pVolume);
		}
		else
		{
			lstInfoKept.push_back(pVolume);
		}
	}
	plstInfo->swap(lstInfoKept);

	pInfoMgr->RebuildNeighbors();
	RebuildNeighbors();
	SetInitialized( pInfoMgr->IsInitialized() );
}
