// ----------------------------------------------------------------------- //
//
// MODULE  : TeamDerezRules.cpp
//
// PURPOSE : Team choice and team scores of Team Derez (game type 8)
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "TeamDerezRules.h"
#include "PlayerObj.h"
#include "TronPlayerObj.h"
#include "TeamMgr.h"
#include "MsgIDs.h"
#include <algorithm>

namespace
{
	// Sub ids of message 200 in Derez and Team Derez (client CSHELL 0x10010280).
	enum
	{
		kSubRoundEnd = 0x33,
		kSubGameStart = 0x35,
		kSubTeamTable = 0x50,
		kSubTeamChange = 0x51,
	};

	// The team colours of the host page (CSHELL 0x100645a2): the ids 0..7.
	const uint8 kNumColors = 8;

	uint32 ClientIdOf(CPlayerObj* pPlayer)
	{
		return (pPlayer && pPlayer->GetClient()) ? g_pLTServer->GetClientID(pPlayer->GetClient()) : (uint32)-1;
	}
}

CTeamDerezRules* CTeamDerezRules::s_pInstance = LTNULL;

CTeamDerezRules::CTeamDerezRules()
{
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aTeams[i].nId = (uint8)i;
	m_nTeamA = m_Options.nTeamColor[0];
	m_nTeamB = m_Options.nTeamColor[1];
	m_nSpectatorColor = 7;
	s_pInstance = this;
}

CTeamDerezRules::~CTeamDerezRules()
{
	if (s_pInstance == this)
		s_pInstance = LTNULL;
}

// Retail 0x1004d6ad..0x1004dae6: the team ids are the colours of the host (team manager +0x334, +0x335). The spectators
// get the last colour below 8 that no team has (+0x336). Retail refuses two equal colours.
void CTeamDerezRules::Init(const DerezGameOptions& options)
{
	m_Options = options;
	m_nTeamA = m_Options.nTeamColor[0];
	m_nTeamB = m_Options.nTeamColor[1];
	if (m_nTeamA == m_nTeamB || m_nTeamA >= kNumColors || m_nTeamB >= kNumColors)
	{
		const DerezGameOptions defaults;
		g_pLTServer->CPrint("TeamDerez: the team colours %d and %d are not valid. The game uses the default colours.", (int)m_nTeamA, (int)m_nTeamB);
		m_nTeamA = defaults.nTeamColor[0];
		m_nTeamB = defaults.nTeamColor[1];
	}
	for (m_nSpectatorColor = kNumColors - 1; m_nSpectatorColor == m_nTeamA || m_nSpectatorColor == m_nTeamB; )
		m_nSpectatorColor--;
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aTeams[i].nMaxMembers = (i == m_nTeamA || i == m_nTeamB) ? m_Options.nMaxTeamSize : 0;
	g_pLTServer->CPrint("TeamDerez: teams %d \"%s\" and %d \"%s\", %d players each.", (int)m_nTeamA, m_Options.sTeamName[0].c_str(),
		(int)m_nTeamB, m_Options.sTeamName[1].c_str(), (int)m_Options.nMaxTeamSize);
}

void CTeamDerezRules::OnLevelStart()
{
	for (int i = 0; i < TronTeamRecord::kNumTeams; i++)
		m_aTeams[i].Reset();
	SendTeamUpdate(m_nTeamA, LTNULL);
	SendTeamUpdate(m_nTeamB, LTNULL);
}

int CTeamDerezRules::GetTeamOfClient(uint32 nClientId) const
{
	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		const std::vector<uint32>& lst = m_aTeams[t].lstMembers;
		for (size_t i = 0; i < lst.size(); i++)
			if (lst[i] == nClientId)
				return t;
	}
	return -1;
}

void CTeamDerezRules::WriteHeader(ILTMessage_Write* pMsg, uint8 nSub) const
{
	pMsg->Writeuint8(MID_DISC_ARENA);
	pMsg->Writeuint8(nSub);
}

// Retail 0x1004f200 (move) with the server team manager (0x10133530). The port copies the change to CTeamMgr.
void CTeamDerezRules::MoveClient(uint32 nClientId, int nTeam)
{
	const int nOld = GetTeamOfClient(nClientId);
	if (nOld >= 0)
	{
		std::vector<uint32>& lst = m_aTeams[nOld].lstMembers;
		for (size_t i = 0; i < lst.size(); i++)
		{
			if (lst[i] == nClientId)
			{
				lst.erase(lst.begin() + i);
				break;
			}
		}
	}
	if (nTeam >= 0)
		m_aTeams[nTeam].lstMembers.push_back(nClientId);

	if (nTeam == m_nTeamA || nTeam == m_nTeamB)
		CTeamMgr::Instance().AddPlayer(nClientId, (uint8)(nTeam == m_nTeamA ? 0 : 1));
	else
		CTeamMgr::Instance().RemovePlayer(nClientId);
}

void CTeamDerezRules::SendTeamChange(uint32 nClientId, int nTeam, HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubTeamChange);
	cMsg.Writeuint32(nClientId);
	cMsg.Writeuint8((uint8)nTeam);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x101330c0: message 122 to one client, or to all clients with no client.
void CTeamDerezRules::SendTeamUpdate(int nTeam, HCLIENT hClient) const
{
	if (nTeam < 0 || nTeam >= TronTeamRecord::kNumTeams)
		return;
	CAutoMessage cMsg;
	m_aTeams[nTeam].WriteUpdate(cMsg);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// Retail 0x101335f0, game type 8: team count, max team size, the two teams, the spectator model team and two
// strings, then the 17 team updates. The members go as sub 0x51, as in the Disc Arena rules of the port.
void CTeamDerezRules::SendTeamTable(HCLIENT hClient) const
{
	CAutoMessage cTable;
	WriteHeader(cTable, kSubTeamTable);
	cTable.Writeuint8(2);
	cTable.Writeuint8(m_Options.nMaxTeamSize);
	cTable.Writeuint8(m_nTeamA);
	cTable.Writeuint8(m_nTeamB);
	cTable.Writeuint8(m_nSpectatorColor);
	cTable.WriteString(m_Options.sTeamName[0].c_str());
	cTable.WriteString(m_Options.sTeamName[1].c_str());
	g_pLTServer->SendToClient(cTable.Read(), hClient, MESSAGE_GUARANTEED);

	for (int t = 0; t < TronTeamRecord::kNumTeams; t++)
	{
		SendTeamUpdate(t, hClient);
		const std::vector<uint32>& lst = m_aTeams[t].lstMembers;
		for (size_t i = 0; i < lst.size(); i++)
			SendTeamChange(lst[i], t, hClient);
	}
}

// Retail 0x1004de30: sub 0x35 with the time left (-1 without a limit). In game type 8 the client opens the
// team screen when its team is 16 (CSHELL 0x10010980).
void CTeamDerezRules::SendGameStart(HCLIENT hClient) const
{
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubGameStart);
	cMsg.Writefloat(-1.0f);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// A client that comes in is on team 16 until it chooses a team.
void CTeamDerezRules::OnPlayerAdded(CPlayerObj* pPlayer)
{
	const uint32 nClientId = ClientIdOf(pPlayer);
	if (nClientId == (uint32)-1)
		return;
	if (GetTeamOfClient(nClientId) < 0)
		MoveClient(nClientId, TronTeamRecord::kSpectatorTeam);
	SendTeamTable(pPlayer->GetClient());
	SendTeamChange(nClientId, GetTeamOfClient(nClientId), LTNULL);
	g_pLTServer->CPrint("TeamDerez: client %u is on team %d.", nClientId, GetTeamOfClient(nClientId));
}

// The port sends sub 0x35 when the client has loaded the world (MID_CLIENT_LOADED): before that, the post-load
// screen of the client replaces the team screen.
void CTeamDerezRules::OnClientLoaded(CPlayerObj* pPlayer)
{
	if (pPlayer && pPlayer->GetClient())
		SendGameStart(pPlayer->GetClient());
}

void CTeamDerezRules::OnClientExit(HCLIENT hClient)
{
	const uint32 nClientId = g_pLTServer->GetClientID(hClient);
	const int nTeam = GetTeamOfClient(nClientId);
	if (nTeam < 0)
		return;
	MoveClient(nClientId, -1);
	SendTeamUpdate(nTeam, LTNULL);
}

// Retail 0x1004f200: move the client, respawn it, tell all clients (sub 0x51) and send the two team updates.
void CTeamDerezRules::ChangeTeam(CPlayerObj* pPlayer, uint32 nClientId, int nTeam)
{
	const int nOld = GetTeamOfClient(nClientId);
	// Retail 0x10133530: a full team sends the player to the spectators.
	if (nTeam != TronTeamRecord::kSpectatorTeam && m_aTeams[nTeam].lstMembers.size() >= m_aTeams[nTeam].nMaxMembers)
	{
		g_pLTServer->CPrint("TeamDerez: team %d is full (%d players).", nTeam, (int)m_aTeams[nTeam].nMaxMembers);
		nTeam = TronTeamRecord::kSpectatorTeam;
	}
	if (nOld == nTeam)
		return;
	MoveClient(nClientId, nTeam);
	if (pPlayer)
	{
		// Retail 0x1004f300..0x1004f358: a team change sets the derezzes of the player to 0. If the player goes to the
		// spectators, the old team also loses the derezzes of the player.
		CPlayerScore* pScore = pPlayer->GetPlayerScore();
		const int32 nFrags = pScore->GetFrags();
		if (nTeam == TronTeamRecord::kSpectatorTeam && nFrags > 0 && nOld >= 0 && nOld < TronTeamRecord::kSpectatorTeam)
			m_aTeams[nOld].nScore = (int16)(m_aTeams[nOld].nScore - nFrags);
		pScore->SetValues(pScore->GetScore(), 0, pScore->GetTags());
		pScore->UpdateClients();
		if (IsKindOf(pPlayer->m_hObject, "CTronPlayerObj"))
			static_cast<CTronPlayerObj*>(pPlayer)->ClearDeathmatchPowerups();
		pPlayer->Respawn();
	}
	SendTeamChange(nClientId, nTeam, LTNULL);
	SendTeamUpdate(nOld, LTNULL);
	SendTeamUpdate(nTeam, LTNULL);
	g_pLTServer->CPrint("TeamDerez: client %u is on team %d.", nClientId, nTeam);
}

// Retail OnMessage 0x1004f030 takes only sub 0x51 (0x1004f070).
bool CTeamDerezRules::OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	if (pMsg->Readuint8() != kSubTeamChange)
		return false;
	const uint32 nClientId = pMsg->Readuint32();
	const int nTeam = pMsg->Readuint8();
	if (nClientId != g_pLTServer->GetClientID(hSender))
	{
		g_pLTServer->CPrint("TeamDerez: client %u asks a team for client %u. The message is ignored.", g_pLTServer->GetClientID(hSender), nClientId);
		return true;
	}
	if (nTeam != m_nTeamA && nTeam != m_nTeamB && nTeam != TronTeamRecord::kSpectatorTeam)
	{
		g_pLTServer->CPrint("TeamDerez: client %u asks for team %d, which is not a team of this game.", nClientId, nTeam);
		return true;
	}
	ChangeTeam((CPlayerObj*)g_pLTServer->GetClientUserData(hSender), nClientId, nTeam);
	return true;
}

// Retail 0x100defd0, the team part for game type 8: the killer team gets +1, a suicide or a team kill -1,
// a death without a killer -1 for the victim team. Both teams must be below 16.
void CTeamDerezRules::OnPlayerDeath(CPlayerObj* pVictim)
{
	const int nVictimTeam = GetTeamOfClient(ClientIdOf(pVictim));
	CPlayerObj* pKiller = dynamic_cast<CPlayerObj*>(g_pLTServer->HandleToObject(pVictim->GetDestructible()->GetLastDamager()));
	int nTeam = nVictimTeam;
	int nChange = -1;
	if (pKiller && pKiller != pVictim)
	{
		nTeam = GetTeamOfClient(ClientIdOf(pKiller));
		nChange = (nTeam == nVictimTeam) ? -1 : 1;
		if (nVictimTeam < 0 || nVictimTeam >= TronTeamRecord::kSpectatorTeam)
			return;
	}
	if (nTeam < 0 || nTeam >= TronTeamRecord::kSpectatorTeam)
		return;
	m_aTeams[nTeam].nScore = (int16)(m_aTeams[nTeam].nScore + nChange);
	SendTeamUpdate(nTeam, LTNULL);
	g_pLTServer->CPrint("TeamDerez: team %d derezzes %d.", nTeam, m_aTeams[nTeam].nScore);
}

// Retail 0x1004f4c0 (game type 8): sub 0x33 to all clients, with the teams that have derezzes, the best first.
// Each entry is the team derezzes and the team index. The client finds the winner or the tie from the scores.
void CTeamDerezRules::OnRoundEnd()
{
	std::vector<std::pair<int16, uint8> > lstTeams;
	for (int t = 0; t < TronTeamRecord::kSpectatorTeam; t++)
	{
		if (m_aTeams[t].nScore > 0)
			lstTeams.push_back(std::make_pair(m_aTeams[t].nScore, (uint8)t));
	}
	std::stable_sort(lstTeams.begin(), lstTeams.end(),
		[](const std::pair<int16, uint8>& a, const std::pair<int16, uint8>& b) { return a.first > b.first; });
	CAutoMessage cMsg;
	WriteHeader(cMsg, kSubRoundEnd);
	cMsg.Writeuint8((uint8)lstTeams.size());
	for (size_t i = 0; i < lstTeams.size(); i++)
	{
		cMsg.Writeuint8((uint8)lstTeams[i].first);
		cMsg.Writeuint8(lstTeams[i].second);
	}
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	g_pLTServer->CPrint("TeamDerez: the round ends, %d teams with derezzes.", (int)lstTeams.size());
}
