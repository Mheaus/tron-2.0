#include "StdAfx.h"
#include "Arena.h"
#include "CommandMgr.h"
#include <algorithm>

LINKFROM_MODULE( Arena );

BEGIN_CLASS(Arena)
	ADD_STRINGPROP_FLAG(Arena, "1", 0)
	ADD_STRINGPROP_FLAG(OnPlayerSpawn, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP_FLAG(OnPlayerDeath, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP_FLAG(OnMatchStart, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP_FLAG(OnMatchEnd, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP_FLAG(OnPointStart, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP_FLAG(OnPointEnd, "", PF_NOTIFYCHANGE)
END_CLASS_DEFAULT_FLAGS(Arena, GameBase, NULL, NULL, CF_ALWAYSLOAD)

CMDMGR_BEGIN_REGISTER_CLASS( Arena )
CMDMGR_END_REGISTER_CLASS( Arena, GameBase )

namespace
{
	const char* const kEventProps[Arena::kNumEvents] =
	{
		"OnPlayerSpawn", "OnPlayerDeath", "OnMatchStart", "OnMatchEnd", "OnPointStart", "OnPointEnd",
	};
}

std::vector<Arena*> Arena::s_lstArenas;

Arena::Arena()
{
	m_nArena = 1;
}

Arena::~Arena()
{
	s_lstArenas.erase(std::remove(s_lstArenas.begin(), s_lstArenas.end(), this), s_lstArenas.end());
}

uint32 Arena::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
			if (fData == PRECREATE_WORLDFILE)
			{
				ReadProp();
			}
			break;

		case MID_INITIALUPDATE:
			if (fData != INITIALUPDATE_SAVEGAME)
			{
				SetNextUpdate(UPDATE_NEVER);
			}
			s_lstArenas.push_back(this);
			break;

		default:
			break;
	}
	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void Arena::ReadProp()
{
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("Arena", &genProp) == LT_OK)
	{
		int nArena = atoi(genProp.m_String);
		if (nArena < 1 || nArena > 255)
		{
			g_pLTServer->CPrint("Arena: Arena '%s' is not a number from 1 to 255. It is arena 1.", genProp.m_String);
			nArena = 1;
		}
		m_nArena = (uint8)nArena;
	}

	for (int i = 0; i < kNumEvents; i++)
	{
		if (g_pLTServer->GetPropGeneric(kEventProps[i], &genProp) == LT_OK)
		{
			m_sCommand[i] = genProp.m_String;
		}
	}
}

void Arena::SendEventCommand(Event eEvent)
{
	if (eEvent < 0 || eEvent >= kNumEvents || m_sCommand[eEvent].empty())
		return;

	if (g_pCmdMgr->IsValidCmd(m_sCommand[eEvent].c_str()))
	{
		g_pCmdMgr->Process(m_sCommand[eEvent].c_str(), m_hObject, m_hObject);
	}
	else
	{
		g_pLTServer->CPrint("Arena %d: the %s command '%s' is not valid.", m_nArena, kEventProps[eEvent], m_sCommand[eEvent].c_str());
	}
}

Arena* Arena::FindArena(uint8 nArena)
{
	for (std::vector<Arena*>::const_iterator it = s_lstArenas.begin(); it != s_lstArenas.end(); ++it)
	{
		if ((*it)->GetArena() == nArena)
			return *it;
	}
	return LTNULL;
}
