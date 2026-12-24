// ----------------------------------------------------------------------- //
//
// MODULE  : TronPlayerObj.h
//
// PURPOSE : Player Object
//
// CREATED : 01/28/01
//
// ----------------------------------------------------------------------- //

#ifndef __TRON_GAME_SERVER_SHELL_H__
#define __TRON_GAME_SERVER_SHELL_H__

#include "GameServerShell.h"
#include "TronVersionMgr.h"
#include "TronMissionButeMgr.h"
#include "LightCycleMgr.h"
#include <memory>

class Body;
class CDiscArenaRules;
class CLightCycleMPRules;
class CTeamDerezRules;

class CTronGameServerShell : public CGameServerShell
{
	public :

		declare_interface(CTronGameServerShell);

        CTronGameServerShell();
		~CTronGameServerShell();

		virtual bool DropInventoryObject(Body* pBody);

	protected:
		virtual LTRESULT OnServerInitialized();
		virtual void OnMessage(HCLIENT hSender, ILTMessage_Read *pMsg);

		virtual void Update(LTFLOAT timeElapsed);
		virtual void PreStartWorld(bool bSwitchingWorlds);
		virtual void PostStartWorld();
		virtual void OnClientExitWorld(HCLIENT hClient);
		virtual void OnRemoveClient(HCLIENT hClient);

		// Tron specific MID_ messages
		void HandlePlayerCompile(HCLIENT hSender, ILTMessage_Read *pMsg);
		void HandleSwatMeleeAttack(HCLIENT hSender, ILTMessage_Read *pMsg);
		void HandleUseEnergy(HCLIENT hSender, ILTMessage_Read *pMsg);

	private:

		virtual CPlayerObj* CreatePlayer(HCLIENT hClient, ModelId ePlayerModelId);
		CTronVersionMgr		m_VersionMgr; // Same as g_pVersionMgr
		CTronMissionButeMgr	m_MissionButeMgr;	// Same as g_pMissionButeMgr
		CLightCycleMgr m_LightCycleMgr; // Same as g_pLightCycleMgr
		std::unique_ptr<CLightCycleMPRules> m_pLightCycleMPRules; // Retail shell +0x19c14, for game type 7 only.
		std::unique_ptr<CDiscArenaRules> m_pDiscArenaRules; // Retail shell +0x19c0c, for Disc Arena and Disc Tournament only.
		std::unique_ptr<CTeamDerezRules> m_pTeamDerezRules; // Retail shell +0x19c10 (Derez rules), team part for game type 8 only.
};


#endif  // __TRON_GAME_SERVER_SHELL_H__