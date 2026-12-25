// ----------------------------------------------------------------------- //
//
// MODULE  : TeamDerezRules.h
//
// PURPOSE : Team choice and team scores of Team Derez (game type 8)
//
// ----------------------------------------------------------------------- //

// Retail Derez rules object (OBJECT.LTO, 0x70 bytes, ctor 0x1004d590, CTronGameServerShell +0x19c10) and the
// team manager it uses (0x10347f40). The port keeps the NOLF2 CTeamMgr for the model and the friendly fire tests,
// and copies each team change to it.

#ifndef __TEAM_DEREZ_RULES_H__
#define __TEAM_DEREZ_RULES_H__

#include "ltbasetypes.h"
#include "DerezGameOptions.h"
#include "TronTeamRecord.h"

class CPlayerObj;
class ILTMessage_Read;
class ILTMessage_Write;

class CTeamDerezRules
{
public:
	CTeamDerezRules();
	~CTeamDerezRules();

	static CTeamDerezRules* Instance() { return s_pInstance; }

	void	Init(const DerezGameOptions& options);
	void	OnLevelStart();
	void	OnPlayerAdded(CPlayerObj* pPlayer);
	void	OnClientLoaded(CPlayerObj* pPlayer);
	void	OnClientExit(HCLIENT hClient);
	void	OnPlayerDeath(CPlayerObj* pVictim);
	void	OnRoundEnd();
	bool	OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg);

	int		GetTeamOfClient(uint32 nClientId) const;

private:
	void	WriteHeader(ILTMessage_Write* pMsg, uint8 nSub) const;
	void	MoveClient(uint32 nClientId, int nTeam);
	void	ChangeTeam(CPlayerObj* pPlayer, uint32 nClientId, int nTeam);
	void	SendTeamChange(uint32 nClientId, int nTeam, HCLIENT hClient) const;
	void	SendTeamUpdate(int nTeam, HCLIENT hClient) const;
	void	SendTeamTable(HCLIENT hClient) const;
	void	SendGameStart(HCLIENT hClient) const;

	static CTeamDerezRules*	s_pInstance;

	TronTeamRecord	m_aTeams[TronTeamRecord::kNumTeams];
	DerezGameOptions	m_Options;
	uint8			m_nTeamA;
	uint8			m_nTeamB;
	uint8			m_nSpectatorColor;
};

#endif // __TEAM_DEREZ_RULES_H__
