/****************************************************************************
;
;	MODULE:			TronMissionButeMgr.h
;
;	PURPOSE:		Tron-specific Mission Bute Manager
;
;	HISTORY:		2/26/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/

#ifndef _TRON_MISSION_BUTE_MGR_H_
#define _TRON_MISSION_BUTE_MGR_H_

#include "MissionButeMgr.h"
#include <string>
#include <vector>

#define MAX_SYSTEM_MEMORY_SLOTS 24

// One DefaultSub<n>, AvailableSub<n> or RandomSub<n> entry of a multiplayer level: "yamp gold".
struct DefaultSubroutine
{
	std::string	sName;
	std::string	sVersion;
};

struct TRONMISSION : public MISSION
{
	TRONMISSION();
	virtual LTBOOL   Init(CButeMgr & buteMgr, const char* aTagName);

	char	szSystemMemory[MAX_SYSTEM_MEMORY_SLOTS+1];
	int		nSystemNameId;		// string id of the system name on the subroutines screen
	int		aBuildNotes[MMGR_MAX_MISSION_LEVELS];	// BuildNotes<level>: the build notes that the level holds
	// Multiplayer levels only. The player also gets the available subroutines and nNumRandomSubs of the random ones, but they
	// are not installed. No retail level has them.
	std::vector<DefaultSubroutine>	lstDefaultSubs;
	std::vector<DefaultSubroutine>	lstAvailableSubs;
	std::vector<DefaultSubroutine>	lstRandomSubs;
	int		nNumRandomSubs = 0;
};

class CTronMissionButeMgr : public CMissionButeMgr
{
	public :

		CTronMissionButeMgr();
		LTBOOL		Init(const char* szAttributeFile=MISSION_DEFAULT_FILE);

		// Retail multiplayer: the empty mission file, then one mission of one level for each world.
		bool		InitMultiplayer(const std::vector<std::string>& lstWorlds);

	protected:

		virtual	MISSION*	CreateMission( ) { return debug_new(TRONMISSION); }
		virtual void		DestroyMission( MISSION* pMission ) { debug_delete( pMission ); }
};

extern CTronMissionButeMgr* g_pTronMissionButeMgr;

#endif // _TRON_MISSION_BUTE_MGR_H_