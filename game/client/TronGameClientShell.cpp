// ----------------------------------------------------------------------- //
//
// MODULE  : TronGameClientShell.cpp
//
// PURPOSE : Game Client Shell - Implementation
//
// CREATED : 11/5/01
//
// (c) 1997-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronGameClientShell.h"
#include "LightCycleGame.h"

#include "MsgIDs.h"

#include "ClientMultiplayerMgr.h"
#include "IServerDir.h"
#include "DiscArenaClient.h"
#include "LightCycleMPClient.h"
#include "LightCycleSpectator.h"
#include "TronClientTeams.h"
#include "MultiplayerMovement.h"
#include "DeathmatchPowerupShared.h"
#include "SubroutineMgr.h"

// Sample rate
int g_nSampleRate = 44100;


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::CTronGameClientShell()
//
//	PURPOSE:	Initialization
//
// ----------------------------------------------------------------------- //

CTronGameClientShell::CTronGameClientShell() : CGameClientShell()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::~CTronGameClientShell()
//
//	PURPOSE:	Destruction
//
// ----------------------------------------------------------------------- //

CTronGameClientShell::~CTronGameClientShell()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::OnEngineInitialized
//
//	PURPOSE:	Wrapper for OnEngineInitialized so we can do something extra
//
// ----------------------------------------------------------------------- //

uint32 CTronGameClientShell::OnEngineInitialized(RMode *pMode, LTGUID *pAppGuid)
{
	uint32 nResult = CGameClientShell::OnEngineInitialized(pMode, pAppGuid);

	g_pLTClient->CPrint("Tron client: commit %s, save version %u", CTronVersionMgr::GetBuildCommit(), m_VersionMgr.GetSaveVersion());

	// Tron levels light characters with narrow DirLights that only the
	// renderer of that time applied to models without the spot cone.
	g_pLTClient->RunConsoleString("ModelLightIgnoreSpotFOV 1");
	g_pLTClient->CPrint("Tron: ModelLightIgnoreSpotFOV 1, static spot lights light models as point lights");

	return nResult;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::ProcessPacket
//
//	PURPOSE:	Handling for connectionless networking packets
//
// ----------------------------------------------------------------------- //

LTRESULT CTronGameClientShell::ProcessPacket(ILTMessage_Read *pMsg, uint8 senderAddr[4], uint16 senderPort)
{
	// Gotta have some data...
	if (pMsg->Size() < 16)
		return LT_OK;

	// Skip the engine-side portion of the message header
	CLTMsgRef_Read cSubMsg(pMsg->SubMsg(8));

	// Remember what address this came from
	g_pClientMultiplayerMgr->SetCurMessageSource(senderAddr, senderPort);

	// Hand it off as if it were a message
	// Note : This has to go through the parent's OnMessage so we handle the message source properly
	CGameClientShell::OnMessage(cSubMsg);

	return LT_OK;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::OnMessage
//
//	PURPOSE:	Message from the server
//
// ----------------------------------------------------------------------- //
void CTronGameClientShell::OnMessage(ILTMessage_Read *pMsg)
{
	// Store the server's address as where this message came from
	uint8 aAddrBuffer[4];
	uint16 nPort;
	g_pLTClient->GetServerIPAddress(aAddrBuffer, &nPort);
	g_pClientMultiplayerMgr->SetCurMessageSource(aAddrBuffer, nPort);

	// The end of a light cycle game shows the light cycle screens, not the end of the campaign.
	pMsg->SeekTo(0);
	uint8 nMessageID = pMsg->Readuint8();
	pMsg->SeekTo(0);
	if (nMessageID == MID_END_GAME && CLightCycleGame::Instance().OnEndGame())
	{
		return;
	}
	// Retail 0x100be8e0: message 122 updates a team record in every team game.
	if (nMessageID == MID_TEAM_UPDATE)
	{
		pMsg->Readuint8();
		CTronClientTeams::Instance().OnTeamUpdate(pMsg);
		return;
	}
	// Retail 0x100afca7: sub 0x96 of message 200 is a Deathmatch power-up in every game type.
	if (nMessageID == MID_DISC_ARENA)
	{
		pMsg->Readuint8();
		const uint8 nSub = pMsg->Readuint8();
		if (nSub == DMPowerup::kPickupSub)
		{
			const uint8 nType = pMsg->Readuint8();
			if (g_pSubroutineMgr)
				g_pSubroutineMgr->OnDeathmatchPowerup(nType);
			return;
		}
		pMsg->SeekTo(0);
	}
	// Retail 0x100afc80 gives message 200 to the arena manager in game types 5 and 6 only.
	const GameType eGameType = GetGameType();
	if (nMessageID == MID_DISC_ARENA && (eGameType == eGameTypeDiscArena || eGameType == eGameTypeDiscTournament))
	{
		pMsg->Readuint8();
		CDiscArenaClient::Instance().OnMessage(pMsg);
		return;
	}
	// Retail 0x100afcc7 gives message 200 to the Derez handler in game types 4 and 8.
	if (nMessageID == MID_DISC_ARENA && (eGameType == eGameTypeDeathmatch || eGameType == eGameTypeTeamDeathmatch))
	{
		pMsg->Readuint8();
		CTronClientTeams::Instance().OnDerezMessage(pMsg);
		return;
	}
	// Retail 0x100afce2 gives message 200 to the light cycle handler in game type 7.
	if (nMessageID == MID_DISC_ARENA && eGameType == eGameTypeMultiplayerLightcycles)
	{
		pMsg->Readuint8();
		CLightCycleMPClient::Instance().OnMessage(pMsg);
		return;
	}

	CGameClientShell::OnMessage(pMsg);
}

void CTronGameClientShell::OnKeyDown(int key, int rep)
{
	if (CLightCycleSpectator::Instance().OnKeyDown(key))
		return;
	CGameClientShell::OnKeyDown(key, rep);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::OnExitWorld()
//
//	PURPOSE:	The state of a multiplayer game ends with the world (retail 0x100a2d30)
//
// ----------------------------------------------------------------------- //

void CTronGameClientShell::OnExitWorld()
{
	CTronClientTeams::Instance().OnExitWorld();
	MultiplayerMovement::Restore();
	m_PlayerMgr.SetFrozen(false);
	CGameClientShell::OnExitWorld();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronGameClientShell::PauseGame()
//
//	PURPOSE:	Pauses/Unpauses the server
//
// ----------------------------------------------------------------------- //

void CTronGameClientShell::PauseGame(bool bPause, bool bPauseSound)
{
	// start with the base "pause" function
	CGameClientShell::PauseGame(bPause, bPauseSound);

	// At shutdown, the player manager ends before the world unloads. An open duplicate dialog then unpauses here.
	if (g_pSubroutineMgr) g_pSubroutineMgr->Pause(bPause);
	if (g_pTronPlayerMgr) g_pTronPlayerMgr->Pause(bPause);
}
