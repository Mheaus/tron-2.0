/****************************************************************************
;
;	MODULE:			TronMissionButeMgr.cpp
;
;	PURPOSE:		Mission bute manager for TRON
;
;	HISTORY:		2/26/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/

#include "StdAfx.h"
#include "TronMissionButeMgr.h"
#include "WeaponMgr.h"

CMissionButeMgr* g_pMissionButeMgr = NULL;
CTronMissionButeMgr* g_pTronMissionButeMgr = NULL;

#define MMGR_MISSION_SYSTEM_MEMORY "SystemMemory"
#define MMGR_MISSION_SYSTEM_NAME_ID "SystemNameId"

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	TRONMISSION::TRONMISSION
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //
TRONMISSION::TRONMISSION() : MISSION()
{
	// Clear our our system memory
	memset(szSystemMemory,0,(MAX_SYSTEM_MEMORY_SLOTS+1)*sizeof(char));
	nSystemNameId = 0;
	memset(aBuildNotes, 0, sizeof(aBuildNotes));
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	TRONMISSION::Init
//
//	PURPOSE:	Build the mission struct
//
// ----------------------------------------------------------------------- //
LTBOOL TRONMISSION::Init(CButeMgr & buteMgr, const char* aTagName)
{
	if(!MISSION::Init(buteMgr,aTagName))
		return LTFALSE;

	szSystemMemory[0] = 0;

	buteMgr.GetString(aTagName, MMGR_MISSION_SYSTEM_MEMORY, szSystemMemory, MAX_SYSTEM_MEMORY_SLOTS);
	nSystemNameId = buteMgr.GetInt(aTagName, MMGR_MISSION_SYSTEM_NAME_ID, 0);

	for (int i = 0; i < nNumLevels && i < MMGR_MAX_MISSION_LEVELS; ++i)
	{
		char szKey[32];
		sprintf(szKey, "BuildNotes%d", i);
		aBuildNotes[i] = buteMgr.GetInt(aTagName, szKey, 0);
	}
	
	// Validation
	if(!szSystemMemory[0] || (strlen(szSystemMemory) < MAX_SYSTEM_MEMORY_SLOTS))
	{
		// Missions.txt wasn't set!
		TRACE("ERROR - %s didn't specify a valid system memory configuration for a mission\n", g_pMissionButeMgr->GetAttributeFile( ));

		// Let's allow us to continue at least
		memset(szSystemMemory,'.',MAX_SYSTEM_MEMORY_SLOTS*sizeof(char));
	}

    return LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronMissionButeMgr::CTronMissionButeMgr
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //
CTronMissionButeMgr::CTronMissionButeMgr() : CMissionButeMgr()
{
    g_pMissionButeMgr = this;
	g_pTronMissionButeMgr = this;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronMissionButeMgr::Init
//
//	PURPOSE:	Initialization
//
// ----------------------------------------------------------------------- //
LTBOOL CTronMissionButeMgr::Init(const char* szAttributeFile)
{
    if(!szAttributeFile) return LTFALSE;
    
	// See if we already have this attribute file loaded.
	if( m_strAttributeFile.GetLength( ) && m_strAttributeFile.CompareNoCase( szAttributeFile ) == 0 )
		return LTTRUE;

	// Start fresh.
	Term( );
    
	if (!Parse(szAttributeFile)) return LTFALSE;

	// Read in the properties for each mission...
	int nNum = 0;
	sprintf(m_aTagName, "%s%d", MMGR_MISSION_TAG, nNum);

	while (m_buteMgr.Exist(m_aTagName))
	{
		TRONMISSION* pMission = ( TRONMISSION* )CreateMission( );

		if (pMission && pMission->Init(m_buteMgr, m_aTagName))
		{
			pMission->nId = nNum;
			m_MissionList.push_back(pMission);
		}
		else
		{
			DestroyMission(pMission);
            return LTFALSE;
		}

		nNum++;
		sprintf(m_aTagName, "%s%d", MMGR_MISSION_TAG, nNum);
	}

    return LTTRUE;
}
// Retail multiplayer worlds have a "<world>INFO.TXT" file with a [Level] tag. DefaultPrim<n> names the
// default weapons and DefaultSub<n> the default subroutines (DM-01INFO.TXT: "disc", "yamp gold"). In the string
// SystemMemory, the digit <n> is the place of DefaultSub<n>. Retail 0x1002dfc0 also reads AvailableSub<n>, RandomSub<n>
// and NumRandomSubs. NumRandomSubs is 0 in all the retail levels.
// The INFO.TXT files are in the rez files, so the engine opens them, as CGameButeMgr::Parse does.
static bool ParseRezFile(CButeMgr& bute, const std::string& sFile)
{
	ILTStream* pStream = LTNULL;
	if (g_pLTBase->OpenFile(sFile.c_str(), &pStream) != LT_OK || !pStream)
		return false;
	uint32 nLen = pStream->GetLen();
	std::vector<char> data(nLen);
	pStream->Read(data.data(), nLen);
	pStream->Release();
	return !!bute.Parse(data.data(), nLen, 0, "");
}

static std::vector<DefaultSubroutine> ReadSubroutines(CButeMgr& bute, const char* szPrefix)
{
	std::vector<DefaultSubroutine> lstSubs;
	for (int i = 0; ; i++)
	{
		char szKey[32];
		LTSNPrintF(szKey, sizeof(szKey), "%s%d", szPrefix, i);
		if (!bute.Exist("Level", szKey))
			return lstSubs;
		char szSub[64] = "";
		bute.GetString("Level", szKey, "", szSub, sizeof(szSub));
		const std::string sSub = szSub;
		const size_t nSpace = sSub.find(' ');
		DefaultSubroutine sub;
		sub.sName = sSub.substr(0, nSpace);
		sub.sVersion = nSpace == std::string::npos ? "alpha" : sSub.substr(nSpace + 1);
		lstSubs.push_back(sub);
	}
}

static void ReadLevelInfo(const std::string& sWorld, TRONMISSION& mission)
{
	LEVEL& level = mission.aLevels[0];
	std::string sFile = sWorld + "INFO.TXT";
	CButeMgr bute;
	if (!ParseRezFile(bute, sFile))
	{
		g_pLTBase->CPrint("MissionButeMgr: cannot read %s. The level has no default weapon.", sFile.c_str());
		return;
	}
	level.nNumDefaultWeapons = 0;
	for (int i = 0; i < MMGR_MAX_WEAPONS; i++)
	{
		char szKey[32];
		LTSNPrintF(szKey, sizeof(szKey), "DefaultPrim%d", i);
		if (!bute.Exist("Level", szKey))
			break;
		char szWeapon[64] = "";
		bute.GetString("Level", szKey, "", szWeapon, sizeof(szWeapon));
		std::string sWeapon = szWeapon;
		WEAPON const* pWeapon = g_pWeaponMgr ? g_pWeaponMgr->GetWeapon(sWeapon.c_str()) : LTNULL;
		if (!pWeapon)
		{
			g_pLTBase->CPrint("MissionButeMgr: %s names the unknown weapon %s. It is skipped.", sFile.c_str(), sWeapon.c_str());
			continue;
		}
		level.aDefaultWeapons[level.nNumDefaultWeapons++] = pWeapon->nId;
	}

	bute.GetString("Level", MMGR_MISSION_SYSTEM_MEMORY, "", mission.szSystemMemory, sizeof(mission.szSystemMemory));
	mission.lstDefaultSubs = ReadSubroutines(bute, "DefaultSub");
	mission.lstAvailableSubs = ReadSubroutines(bute, "AvailableSub");
	mission.lstRandomSubs = ReadSubroutines(bute, "RandomSub");
	mission.nNumRandomSubs = bute.GetInt("Level", "NumRandomSubs", 0);
}

bool CTronMissionButeMgr::InitMultiplayer(const std::vector<std::string>& lstWorlds)
{
	// The empty file loads once; the missions of the last call are replaced.
	m_strAttributeFile.Empty();
	if (!Init(MISSION_MP_FILE))
		return false;

	for (const std::string& sWorld : lstWorlds)
	{
		if (sWorld.empty() || sWorld.size() >= MMGR_MAX_LEVEL_FILE_PATH)
		{
			g_pLTBase->CPrint("MissionButeMgr: the world '%s' is empty or longer than %d characters. It is skipped.", sWorld.c_str(), MMGR_MAX_LEVEL_FILE_PATH - 1);
			continue;
		}
		TRONMISSION* pMission = (TRONMISSION*)CreateMission();
		pMission->nId = (int)m_MissionList.size();
		pMission->nNumLevels = 1;
		LTStrCpy(pMission->aLevels[0].szLevel, sWorld.c_str(), sizeof(pMission->aLevels[0].szLevel));
		ReadLevelInfo(sWorld, *pMission);
		// The player spawns with the first default weapon in the hands (retail DM: the disc).
		if (pMission->aLevels[0].nNumDefaultWeapons > 0)
			pMission->nSelectedWeapon = pMission->aLevels[0].aDefaultWeapons[0];
		m_MissionList.push_back(pMission);
	}

	if (m_MissionList.empty())
	{
		g_pLTBase->CPrint("MissionButeMgr: the multiplayer game has no world.");
		return false;
	}
	return true;
}
