#include "StdAfx.h"
#include "ArenaStartPoint.h"

LINKFROM_MODULE( ArenaStartPoint );

BEGIN_CLASS(ArenaStartPoint)
	ADD_STRINGPROP_FLAG(Type, "Spectator", PF_STATICLIST)
	ADD_STRINGPROP_FLAG(Arena, "1", 0)
END_CLASS_DEFAULT_FLAGS_PLUGIN(ArenaStartPoint, GameStartPoint, NULL, NULL, CF_ALWAYSLOAD, CGameStartPointPlugin)

CMDMGR_BEGIN_REGISTER_CLASS( ArenaStartPoint )
CMDMGR_END_REGISTER_CLASS( ArenaStartPoint, GameStartPoint )

ArenaStartPoint::ArenaStartPoint()
{
	m_eSide = kSideSpectator;
	m_nArena = 1;
}

uint32 ArenaStartPoint::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	if (messageID == MID_PRECREATE && fData == PRECREATE_WORLDFILE)
	{
		ReadArenaProps();
	}
	return GameStartPoint::EngineMessageFn(messageID, pData, fData);
}

void ArenaStartPoint::ReadArenaProps()
{
	GenericProp genProp;
	char szName[64] = "";
	if (g_pLTServer->GetPropGeneric("Name", &genProp) == LT_OK)
	{
		LTStrCpy(szName, genProp.m_String, sizeof(szName));
	}

	// The retail worlds use only these three values (DiscArena01..05, DM-01..03).
	if (g_pLTServer->GetPropGeneric("Type", &genProp) == LT_OK)
	{
		if (stricmp(genProp.m_String, "Team 1") == 0)
			m_eSide = kSideTeam1;
		else if (stricmp(genProp.m_String, "Team 2") == 0)
			m_eSide = kSideTeam2;
		else if (stricmp(genProp.m_String, "Spectator") == 0)
			m_eSide = kSideSpectator;
		else
			g_pLTServer->CPrint("ArenaStartPoint %s: unknown Type '%s'. It is a spectator point.", szName, genProp.m_String);
	}

	if (g_pLTServer->GetPropGeneric("Arena", &genProp) == LT_OK)
	{
		int nArena = atoi(genProp.m_String);
		if (nArena < 1 || nArena > 255)
		{
			g_pLTServer->CPrint("ArenaStartPoint %s: Arena '%s' is not a number from 1 to 255. It is arena 1.", szName, genProp.m_String);
			nArena = 1;
		}
		m_nArena = (uint8)nArena;
	}
}
