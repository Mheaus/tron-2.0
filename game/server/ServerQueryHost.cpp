// ----------------------------------------------------------------------- //
//
// MODULE  : ServerQueryHost.cpp
//
// PURPOSE : The host of a multiplayer game answers the server list queries of the LAN
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "ServerQueryHost.h"
#include "ServerQueryProtocol.h"
#include "AutoMessage.h"
#include "GameServerShell.h"
#include "NetDefs.h"
#include "PlayerObj.h"
#include "ServerUtilities.h"
#include "VersionMgr.h"

#include <chrono>

namespace
{
	// A reply is larger than its query. The limit keeps a flood of queries from becoming a larger flood of replies.
	const int kMaxRepliesPerSecond = 40;

	bool TakeReplySlot()
	{
		typedef std::chrono::steady_clock Clock;
		static Clock::time_point s_WindowStart;
		static int s_nReplies = 0;
		Clock::time_point now = Clock::now();
		if (now - s_WindowStart >= std::chrono::seconds(1))
		{
			s_WindowStart = now;
			s_nReplies = 0;
		}
		return s_nReplies++ < kMaxRepliesPerSecond;
	}

	void LogRefusal(bool bNotLan, const uint8 aAddress[4])
	{
		typedef std::chrono::steady_clock Clock;
		static Clock::time_point s_LastLog;
		static uint32 s_nNotLogged = 0;
		Clock::time_point now = Clock::now();
		if (now - s_LastLog < std::chrono::seconds(1))
		{
			s_nNotLogged++;
			return;
		}
		g_pLTServer->CPrint("ServerQuery: no reply to %d.%d.%d.%d: %s (%u more since the last line).", (int)aAddress[0], (int)aAddress[1], (int)aAddress[2], (int)aAddress[3],
			bNotLan ? "the address is not on the LAN" : "too many queries in this second", s_nNotLogged);
		s_LastLog = now;
		s_nNotLogged = 0;
	}

	std::string GetMapName()
	{
		std::string sWorld = g_pGameServerShell->GetCurLevel();
		size_t nSlash = sWorld.find_last_of("\\/");
		return nSlash == std::string::npos ? sWorld : sWorld.substr(nSlash + 1);
	}

	// Retail OBJECT.LTO 0x10109ce0.
	int GetTeamplay(uint8 nTeamSize)
	{
		return nTeamSize > 1 ? nTeamSize : 0;
	}

	void AddDiscOptions(ServerQuery::Info& info, const DiscArenaGameOptions& da, bool bTournament)
	{
		info.Add("teamplay", GetTeamplay(da.nMaxTeamSize));
		if (!bTournament)
		{
			info.Add("fraglimit", da.nWinLimit);
			info.Add("timelimit", da.nTimeLimit);
		}
		info.Add("friendlyfire", da.bFriendlyFire);
		info.Add("waitweaps", da.bDiscsInSpectator);
		info.Add("autoaim", da.bAllowAutoAim);
		info.Add("matchpoints", da.nPointsPerMatch);
		info.Add("matchtime", da.nMatchTimeLimit);
		info.Add("gamespermap", da.nGamesPerMap);
		info.Add("maxping", da.nMaxPing);
		info.Add("aircontrol", da.nAirControl);
	}

	void AddLightCycleOptions(ServerQuery::Info& info, const LightCycleMPGameOptions& lc)
	{
		info.Add("teamplay", GetTeamplay(lc.nMaxTeamSize));
		info.Add("fraglimit", lc.nTotalPoints);
		info.Add("timelimit", lc.nTotalTime);
		info.Add("cycletype", (int)lc.nAllowedCycleType);
		info.Add("traillength", (int)lc.nTrailLength);
		info.Add("gamespermap", lc.nTotalRaces);
		info.Add("maxping", lc.nMaxPing);
		info.Add("killpoints", lc.nKillPointValue);
		info.Add("deathpoints", lc.nSelfKillPointValue);
		info.Add("winpoints", lc.nWinRacePointValue);
		info.Add("powerups", (int)lc.nPowerups);
	}

	// The port option blocks have no team size, auto aim, ping limit or air control for these two types.
	void AddDerezOptions(ServerQuery::Info& info, ServerGameOptions& options)
	{
		const DMGameOptions& dm = options.GetDeathmatch();
		info.Add("fraglimit", dm.m_nScoreLimit);
		info.Add("timelimit", dm.m_nTimeLimit);
		info.Add("gamespermap", dm.m_nRounds);
		info.Add("runspeed", dm.m_nRunSpeed);
	}

	void AddTeamDerezOptions(ServerQuery::Info& info, ServerGameOptions& options)
	{
		const TeamDMGameOptions& tdm = options.GetTeamDeathmatch();
		info.Add("fraglimit", tdm.m_nScoreLimit);
		info.Add("timelimit", tdm.m_nTimeLimit);
		info.Add("friendlyfire", tdm.m_bFriendlyFire);
		info.Add("gamespermap", tdm.m_nRounds);
		info.Add("runspeed", tdm.m_nRunSpeed);
	}

	// Retail OBJECT.LTO 0x1005e861.
	int GetScore(GameType eType, CPlayerObj* pPlayer)
	{
		switch (eType)
		{
		case eGameTypeDeathmatch:
		case eGameTypeTeamDeathmatch:
			return pPlayer->GetPlayerScore()->GetFrags();
		case eGameTypeMultiplayerLightcycles:
			return pPlayer->GetPlayerScore()->GetScore();
		default:
			{
				// Retail sends the game wins (+0x31a8). CDiscArenaRules keeps them private.
				static bool s_bLogged = false;
				if (!s_bLogged)
					g_pLTServer->CPrint("ServerQuery: the player scores of game type %d are not sent. They read 0.", (int)eType);
				s_bLogged = true;
				return 0;
			}
		}
	}

	// The order of the keys is the retail order (OBJECT.LTO 0x1005e749).
	ServerQuery::Info MakeInfo()
	{
		ServerGameOptions& options = g_pGameServerShell->GetServerGameOptions();
		const GameType eType = options.m_eGameType;

		ServerQuery::Info info;
		for (CPlayerObj* pObj : CPlayerObj::GetPlayerObjList())
		{
			if (!pObj || !pObj->GetClient())
				continue;
			ServerQuery::Player player;
			player.sName = pObj->GetNetUniqueName();
			player.nScore = GetScore(eType, pObj);
			player.nPing = (int)g_pGameServerShell->GetPlayerPing(pObj);
			info.aPlayers.push_back(player);
		}

		info.Add("hostname", std::string(options.GetSessionName()));
		info.Add("gamever", std::string(g_pVersionMgr->GetNetVersion()));
		info.Add("mapname", GetMapName());
		info.Add("gametype", std::string(ServerQuery::GetGameTypeName(GameTypeToRetail(eType))));
		info.Add("numplayers", (int)info.aPlayers.size());
		info.Add("maxplayers", options.GetMaxPlayers());
		info.Add("gamemode", std::string("openplaying"));
		info.Add("hostport", options.m_nPort);
		info.Add("modname", options.m_sModName);
		if (options.m_bUsePassword)
			info.Add("password", 1);
		info.Add("dedicated", options.m_bDedicated);

		switch (eType)
		{
		case eGameTypeDiscArena: AddDiscOptions(info, options.m_DiscArena, false); break;
		case eGameTypeDiscTournament: AddDiscOptions(info, options.m_DiscArena, true); break;
		case eGameTypeMultiplayerLightcycles: AddLightCycleOptions(info, options.m_LightCycleMP); break;
		case eGameTypeDeathmatch: AddDerezOptions(info, options); break;
		case eGameTypeTeamDeathmatch: AddTeamDerezOptions(info, options); break;
		default: break;
		}
		return info;
	}
}

bool ServerQueryHost::OnPacket(ILTMessage_Read* pMsg, const uint8 aAddress[4], uint16 nPort)
{
	const uint32 nBits = pMsg->Size();
	if (nBits == 0 || nBits % 8 != 0 || nBits / 8 > ServerQuery::kMaxQuerySize)
		return false;
	uint8 aQuery[ServerQuery::kMaxQuerySize];
	pMsg->SeekTo(0);
	pMsg->ReadData(aQuery, nBits);
	pMsg->SeekTo(0);

	const ServerQuery::Query eQuery = ServerQuery::Classify(aQuery, nBits / 8);
	if (eQuery == ServerQuery::kQueryNone)
		return false;
	if (!IsMultiplayerGame())
		return true;
	if (!ServerQuery::IsLanAddress(aAddress))
	{
		LogRefusal(true, aAddress);
		return true;
	}
	if (!TakeReplySlot())
	{
		LogRefusal(false, aAddress);
		return true;
	}

	bool bCut = false;
	const std::vector<uint8> aReply = ServerQuery::BuildReply(aQuery, nBits / 8, eQuery == ServerQuery::kQueryEcho ? ServerQuery::Info() : MakeInfo(), &bCut);
	static bool s_bCutLogged = false;
	if (bCut && !s_bCutLogged)
	{
		g_pLTServer->CPrint("ServerQuery: the server info is larger than %d bytes. The reply leaves out the last players.", (int)ServerQuery::kMaxReplySize);
		s_bCutLogged = true;
	}
	if (aReply.empty())
		return true;

	char szAddress[16];
	snprintf(szAddress, sizeof(szAddress), "%d.%d.%d.%d", (int)aAddress[0], (int)aAddress[1], (int)aAddress[2], (int)aAddress[3]);
	CAutoMessage cMsg;
	cMsg.WriteData(aReply.data(), (uint32)aReply.size() * 8);
	LTRESULT res = g_pLTServer->SendTo(cMsg.Read(), szAddress, nPort);
	if (res != LT_OK)
		g_pLTServer->CPrint("ServerQuery: the reply to %s:%d fails (%d).", szAddress, (int)nPort, (int)res);
	return true;
}
