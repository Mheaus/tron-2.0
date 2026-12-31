// ----------------------------------------------------------------------- //
//
// MODULE  : TronGameServerShell.cpp
//
// PURPOSE : The game's server shell - Implementation
//
// CREATED : 9/17/97
//
// (c) 1997-2000 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "TronGameServerShell.h"
#include "ClientMsgGate.h"
#include "ClientMsgRules.h"
#include "GameStartPoint.h"
#include "TronPlayerObj.h"
#include "CoreDump.h"
#include "Body.h"
#include "TestBotServer.h"
#include "RunRecorderServer.h"
#include "DiscArenaRules.h"
#include "DerezRules.h"
#include "LightCycleMPRules.h"
#include "ServerMissionMgr.h"

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::CTronGameServerShell()
//
//	PURPOSE:	Initialize
//
// ----------------------------------------------------------------------- //
CTronGameServerShell::CTronGameServerShell() : CGameServerShell()
{
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::~CTronGameServerShell()
//
//	PURPOSE:	Deallocate
//
// ----------------------------------------------------------------------- //
CTronGameServerShell::~CTronGameServerShell()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::OnServerInititalized
//
//	PURPOSE:	What to do when the server is initialized
//
// ----------------------------------------------------------------------- //
LTRESULT CTronGameServerShell::OnServerInitialized()
{
	LTRESULT res = CGameServerShell::OnServerInitialized();

	g_pLTServer->CPrint( "Tron server: commit %s, save version %u", CTronVersionMgr::GetBuildCommit( ), m_VersionMgr.GetSaveVersion( ));
	
	m_LightCycleMgr.Init();

	return res;
}

void CTronGameServerShell::PreStartWorld(bool bSwitchingWorlds)
{
	CGameServerShell::PreStartWorld(bSwitchingWorlds);
	m_LightCycleMgr.ClearWorld();
	if (m_pDiscArenaRules)
		m_pDiscArenaRules->OnLevelEnd();
	if (m_pDerezRules)
		m_pDerezRules->OnLevelEnd();
	if (m_pLightCycleMPRules)
		m_pLightCycleMPRules->OnLevelEnd();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::CreatePlayer()
//
//	PURPOSE:	Create the player object, and associated it with the client.
//
// ----------------------------------------------------------------------- //
CPlayerObj* CTronGameServerShell::CreatePlayer(HCLIENT hClient, ModelId ePlayerModelId)
{
	ObjectCreateStruct theStruct;
	INIT_OBJECTCREATESTRUCT(theStruct);

    theStruct.m_Rotation.Init();
	VEC_INIT(theStruct.m_Pos);
	theStruct.m_Flags = 0;

    HCLASS hClass = g_pLTServer->GetClass("CTronPlayerObj");

	GameStartPoint* pStartPoint = FindStartPoint(LTNULL);
	if (pStartPoint)
	{
		g_pLTServer->GetObjectPos(pStartPoint->m_hObject, &(theStruct.m_Pos));
	}

	CTronPlayerObj* pPlayer = NULL;
	if (hClass)
	{
		theStruct.m_UserData = ePlayerModelId;
        pPlayer = (CTronPlayerObj*) g_pLTServer->CreateObject(hClass, &theStruct);
	}

	return pPlayer;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::OnMessage
//
//	PURPOSE:	Message from the client
//
// ----------------------------------------------------------------------- //
void CTronGameServerShell::OnMessage(HCLIENT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	uint8 messageID = pMsg->Readuint8();

	if (!ClientMsgGate::Allows(hSender, messageID))
		return;

	switch (messageID)
	{
		case MID_COMPILE:	HandlePlayerCompile	(hSender, pMsg);	break;
		case MID_SWAT_MELEE_ATTACK:	HandleSwatMeleeAttack	(hSender, pMsg);	break;
		case MID_PLAYER_USE_ENERGY:	HandleUseEnergy	(hSender, pMsg);	break;
		case MID_LIGHT_CYCLE_INFO:	m_LightCycleMgr.HandleClientMessage(hSender, pMsg);	break;
		case MID_TESTBOT:	TestBotServer::OnMessage(hSender, pMsg);	break;
		case MID_DISC_ARENA:
			if (m_pDerezRules)
			{
				if (!m_pDerezRules->OnMessage(hSender, pMsg))
					g_pLTServer->CPrint("Derez: a client message 200 with an unknown sub id. The message is ignored.");
				break;
			}
			if (m_pLightCycleMPRules)
			{
				m_pLightCycleMPRules->OnMessage(hSender, pMsg);
				break;
			}
			if (!m_pDiscArenaRules || !m_pDiscArenaRules->OnMessage(hSender, pMsg))
				g_pLTServer->CPrint("DiscArena: a client message 200 without Disc Arena rules, or with an unknown sub id. The message is ignored.");
			break;
		case MID_PLAYER_RESPAWN:
			if (m_pDiscArenaRules)
			{
				CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hSender);
				if (pPlayer && pPlayer->CanRespawn())
					m_pDiscArenaRules->OnRespawnRequest(pPlayer);
			}
			else if (m_pDerezRules)
			{
				CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hSender);
				if (pPlayer && pPlayer->CanRespawn())
					m_pDerezRules->OnRespawnRequest(pPlayer);
			}
			else
				CGameServerShell::OnMessage(hSender, pMsg);
			break;
		case MID_CLIENT_LOADED:
			CGameServerShell::OnMessage(hSender, pMsg);
			if (m_pLightCycleMPRules)
				m_pLightCycleMPRules->OnClientLoaded((CPlayerObj*)g_pLTServer->GetClientUserData(hSender));
			break;
		case MID_PLAYER_MULTIPLAYER_INIT:
			if (m_pLightCycleMPRules)
				m_pLightCycleMPRules->MoveToSpectatorPoint((CPlayerObj*)g_pLTServer->GetClientUserData(hSender));
			CGameServerShell::OnMessage(hSender, pMsg);
			// Retail 0x100d5cc0 calls 0x1005eec0 one time, after the respawn. The client can send MID_CLIENT_LOADED more than one time.
			if (m_pDerezRules || m_pDiscArenaRules)
			{
				if (CTronPlayerObj* pPlayer = (CTronPlayerObj*)g_pLTServer->GetClientUserData(hSender))
					pPlayer->SendLevelDefaults();
			}
			if (m_pDiscArenaRules)
				m_pDiscArenaRules->OnPlayerAdded((CPlayerObj*)g_pLTServer->GetClientUserData(hSender));
			if (m_pLightCycleMPRules)
				m_pLightCycleMPRules->OnPlayerAdded((CPlayerObj*)g_pLTServer->GetClientUserData(hSender));
			if (m_pDerezRules)
				m_pDerezRules->OnPlayerAdded((CPlayerObj*)g_pLTServer->GetClientUserData(hSender));
			break;
		default: CGameServerShell::OnMessage(hSender,pMsg);
	}
}

void CTronGameServerShell::Update(LTFLOAT timeElapsed)
{
	// Base class first
	CGameServerShell::Update(timeElapsed);

	// Now update the light cycle manager
	m_LightCycleMgr.Update();
	if (m_pDiscArenaRules)
		m_pDiscArenaRules->Update();
	if (m_pDerezRules)
		m_pDerezRules->Update();
	if (m_pLightCycleMPRules)
		m_pLightCycleMPRules->Update();
	TestBotServer::Update();
	RunRecorderServer::Update(timeElapsed);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::HandlePlayerCompile
//
//	PURPOSE:	Message from the client
//
// ----------------------------------------------------------------------- //
void CTronGameServerShell::HandlePlayerCompile(HCLIENT hSender, ILTMessage_Read *pMsg)
{
	// Handle the compile message
	CTronPlayerObj* pPlayer = (CTronPlayerObj*)g_pLTServer->GetClientUserData(hSender);

	if (pPlayer)
	{
		pPlayer->HandleCompile(pMsg);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::HandleSwatMeleeAttack
//
//	PURPOSE:	The swat block of the client hits
//
// ----------------------------------------------------------------------- //
void CTronGameServerShell::HandleSwatMeleeAttack(HCLIENT hSender, ILTMessage_Read *pMsg)
{
	CTronPlayerObj* pPlayer = (CTronPlayerObj*)g_pLTServer->GetClientUserData(hSender);

	if (pPlayer)
	{
		pPlayer->HandleSwatMeleeAttack(pMsg);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameServerShell::HandleUseEnergy
//
//	PURPOSE:	A weapon of the client uses energy
//
// ----------------------------------------------------------------------- //
void CTronGameServerShell::HandleUseEnergy(HCLIENT hSender, ILTMessage_Read *pMsg)
{
	CTronPlayerObj* pPlayer = (CTronPlayerObj*)g_pLTServer->GetClientUserData(hSender);

	if (pPlayer)
	{
		float fAmount = pMsg->Readfloat();
		// Only the Energy Claw gives energy.
		if (ClientMsgGate::IsRemotePlayer(hSender) && fAmount < 0.0f && !pPlayer->HoldsEnergyClaw())
		{
			ClientMsgGate::LogRefusal(hSender, "energy without the weapon that takes it");
			return;
		}
		pPlayer->UseEnergy(fAmount);
	}
}

bool CTronGameServerShell::DropInventoryObject(Body* pBody)
{
	// Sanity check
	ASSERT(pBody);
	if(!pBody)
		return false;

	// Retail 0x1005ea6f: no core dump for a character without items and without energy.
	// Retail 0x1005eb1b: a character without energy gives no hit points either.
	const bool bHasEnergy = pBody->GetEnergy() != 0.0f;
	if( !bHasEnergy && pBody->GetTronItems().empty() )
		return false;

	// Check the position of the object
	LTVector vPos;
	g_pLTServer->GetObjectPos(pBody->m_hObject,&vPos);

	// Now create a Core Dump object there
	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	ocs.m_Rotation.Init();
	ocs.m_Pos = vPos;

	CoreDump* pObj;
	HCLASS hClass = g_pLTServer->GetClass("CoreDump");
	if(hClass)
	{
		// Here's where we actually create the object
		pObj = (CoreDump*)g_pLTServer->CreateObject(hClass, &ocs);
		if(pObj)
		{
			// Fill out the inventory
			pObj->SetInventory(pBody->GetInventory());
			pObj->SetTronItems(pBody->GetTronItems());
			pObj->Init(pBody->GetEnergy(), bHasEnergy ? g_pModelButeMgr->GetModelHitpointsDropped(pBody->GetModelId()) : 0.0f);
			return true;
		}
		else
		{
			// Couldn't create the object
			ASSERT(FALSE);
		}
	}
	else
	{
		// Couldn't find the class
		ASSERT(FALSE);
	}

	return false;
}

// Retail 0x1002e1e8..0x1002e368: the list is AvailableSub<n>, then NumRandomSubs different entries of RandomSub<n>.
void CTronGameServerShell::PickLevelSubroutines()
{
	m_lstLevelSubs.clear();
	if (!IsMultiplayerGame() || !g_pServerMissionMgr)
		return;
	const TRONMISSION* pMission = static_cast<const TRONMISSION*>(g_pMissionButeMgr->GetMission(g_pServerMissionMgr->GetCurrentMission()));
	if (!pMission)
		return;
	m_lstLevelSubs = pMission->lstAvailableSubs;
	std::vector<DefaultSubroutine> lstRandom = pMission->lstRandomSubs;
	const int nCount = (int)lstRandom.size();
	if (pMission->nNumRandomSubs < 0 || pMission->nNumRandomSubs > nCount)
	{
		g_pLTServer->CPrint("The level asks for %d random subroutines of %d. The players get none.", pMission->nNumRandomSubs, nCount);
		return;
	}
	for (int i = 0; i < pMission->nNumRandomSubs; i++)
	{
		std::swap(lstRandom[i], lstRandom[GetRandom(i, nCount - 1)]);
		m_lstLevelSubs.push_back(lstRandom[i]);
	}
}

// Retail creates the rules object in OnServerInitialized (0x1005d99d) and starts it at each world start
// (shell slot 17, 0x1005f100). The port waits for the world, because the Arena objects come with it.
void CTronGameServerShell::PostStartWorld()
{
	CGameServerShell::PostStartWorld();
	PickLevelSubroutines();
	const GameType eGameType = GetGameType();
	const uint32 nNumMaps = g_pServerMissionMgr ? (uint32)g_pServerMissionMgr->GetCampaign().size() : 1;
	// Retail 0x1005d8e9: the light cycle rules for game type 7.
	if (eGameType != eGameTypeMultiplayerLightcycles)
	{
		m_pLightCycleMPRules.reset();
	}
	else
	{
		if (!m_pLightCycleMPRules)
		{
			m_pLightCycleMPRules.reset(new CLightCycleMPRules());
			m_pLightCycleMPRules->Init(GetServerGameOptions().m_LightCycleMP, nNumMaps);
		}
		m_pLightCycleMPRules->OnLevelStart();
	}
	// Retail 0x1005db01: the Derez rules for game types 4 and 8.
	if (eGameType != eGameTypeDeathmatch && eGameType != eGameTypeTeamDeathmatch)
	{
		m_pDerezRules.reset();
	}
	else
	{
		if (!m_pDerezRules)
		{
			m_pDerezRules.reset(new CDerezRules());
			m_pDerezRules->Init(eGameType, GetServerGameOptions().m_Derez, nNumMaps);
		}
		m_pDerezRules->OnLevelStart();
	}
	if (eGameType != eGameTypeDiscArena && eGameType != eGameTypeDiscTournament)
	{
		m_pDiscArenaRules.reset();
		return;
	}
	if (!m_pDiscArenaRules)
	{
		m_pDiscArenaRules.reset(new CDiscArenaRules());
		m_pDiscArenaRules->Init(eGameType, GetServerGameOptions().m_DiscArena, nNumMaps);
	}
	m_pDiscArenaRules->OnLevelStart();
}

void CTronGameServerShell::OnClientExitWorld(HCLIENT hClient)
{
	if (m_pDerezRules)
		m_pDerezRules->OnClientExit(hClient);
	if (m_pDiscArenaRules)
		m_pDiscArenaRules->OnClientExit(hClient);
	if (m_pLightCycleMPRules)
		m_pLightCycleMPRules->OnClientExit(hClient);
	CGameServerShell::OnClientExitWorld(hClient);
}

void CTronGameServerShell::OnRemoveClient(HCLIENT hClient)
{
	if (m_pLightCycleMPRules)
		m_pLightCycleMPRules->OnClientRemoved(hClient);
	CGameServerShell::OnRemoveClient(hClient);
}
