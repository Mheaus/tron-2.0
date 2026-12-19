//----------------------------------------------------------------------------
//              
//	MODULE:		AIInformationVolumeMgr.h
//              
//	PURPOSE:	AIInformationVolumeMgr declaration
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

#ifndef __AIINFORMATIONVOLUME_H__
#define __AIINFORMATIONVOLUME_H__

#if _MSC_VER >= 1000
#pragma once
#endif // _MSC_VER >= 1000

// Includes
#include "AISpatialRepresentationMgr.h"

// Forward declarations

// Globals

// Statics

class AIInformationVolume;
class AIVolumePlayerInfo;

//----------------------------------------------------------------------------
//              
//	CLASS:		CAIInformationVolumeMgr
//              
//	PURPOSE:	Mgr class for the InformationVolume system.  Used to query the
//				InformationVolume system for volumes/information as well as 	
//              
//----------------------------------------------------------------------------
class CAIInformationVolumeMgr : public CAISpatialRepresentationMgr
{
public:
	// Ctors/Dtors/etc

	CAIInformationVolumeMgr();
	virtual ~CAIInformationVolumeMgr();

	void Init();

	AIInformationVolume* FindContainingVolume(HOBJECT hObject, const LTVector& vPos, int iAxisMask, LTFLOAT fVerticalThreshhold = 0.0f, AISpatialRepresentation* pVolumeStart = LTNULL, LTBOOL bBruteForce = LTTRUE);

protected:
	// Copy Constructor and Asignment Operator private to prevent 
	// automatic generation and inappropriate, unintentional use
	CAIInformationVolumeMgr(const CAIInformationVolumeMgr& rhs) {}
	CAIInformationVolumeMgr& operator=(const CAIInformationVolumeMgr& rhs )  = delete;
};


//----------------------------------------------------------------------------
//              
//	CLASS:		CAIPlayerInfoVolumeMgr
//              
//	PURPOSE:	Mgr class for the AIVolumePlayerInfo volumes.  Retail keeps
//				them in their own mgr (0x101988b0, Init 0x10198910), not in
//				the InformationVolume mgr.
//              
//----------------------------------------------------------------------------
class CAIPlayerInfoVolumeMgr : public CAISpatialRepresentationMgr
{
public:
	CAIPlayerInfoVolumeMgr();
	virtual ~CAIPlayerInfoVolumeMgr();

	void Init();
	void TakeVolumesFromOldSave(CAIInformationVolumeMgr* pInfoMgr);

	AIVolumePlayerInfo* FindContainingVolume(HOBJECT hObject, const LTVector& vPos, int iAxisMask, LTFLOAT fVerticalThreshhold = 0.0f, AISpatialRepresentation* pVolumeStart = LTNULL, LTBOOL bBruteForce = LTTRUE);

protected:
	CAIPlayerInfoVolumeMgr(const CAIPlayerInfoVolumeMgr& rhs) {}
	CAIPlayerInfoVolumeMgr& operator=(const CAIPlayerInfoVolumeMgr& rhs )  = delete;
};

#endif // __AIINFORMATIONVOLUMEMGR_H__