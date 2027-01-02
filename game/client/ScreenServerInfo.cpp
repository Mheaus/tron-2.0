// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenServerInfo.cpp
//
// PURPOSE : Server Info tab of the retail join screens
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenServerInfo.h"
#include "ScreenCommands.h"
#include "LayoutMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrYes = 53,
		kStrNo = 54,
		kStrNone = 61,
		kStrServerName = 385,
		kStrNoServer = 3240,
		kStrDerez = 3700,
		kStrTeamDerez = 3701,
		kStrRunSpeed = 3705,
		kStrDerezLimit = 3711,
		kStrDedicated = 3910,
		kStrLocked = 3914,
		kStrDiscArena = 3921,
		kStrDiscTournament = 3922,
		kStrLightCycles = 3923,
		kStrTeamSize = 3926,
		kStrFriendlyFire = 3928,
		kStrGameType = 3930,
		kStrHelpRefresh = 3942,
		kStrPlayers = 3949,
		kStrMapName = 3951,
		kStrPointsPerMatch = 3958,
		kStrMatchTime = 3960,
		kStrMatchesWonLimit = 3962,
		kStrTimeLimit = 3964,
		kStrGamesPerMap = 3966,
		kStrAirControl = 3970,
		kStrSpectatorDiscs = 3982,
		kStrAutoAim = 3989,
		kStrCycleType = 9624,
		kStrTrailLength = 9648,
		kStrTotalRaces = 9902,
		kStrTotalPoints = 9904,
		kStrTotalTime = 9906,
		kStrMaxPing = 9908,
		kStrDerezPoints = 9914,
		kStrSelfDerezPoints = 9916,
		kStrWinRacePoints = 9918,
	};

	enum
	{
		CMD_SI_REFRESH = 0x434,
	};

	const int kFixedStrings[] = { kStrServerName, kStrMapName, kStrLocked, kStrDedicated, kStrGameType };

	enum OptionKind
	{
		kOptionInt,
		kOptionYesNo,
		kOptionTeamSize,
		kOptionNegative,
		kOptionCycleType,
		kOptionTrailLength,
	};

	struct Option
	{
		int			nStr;
		const char*	sKey;
		OptionKind	eKind;
	};

	// Retail CSHELL 0x1007e094..0x100809f3 (labels) and 0x100816f0..0x100827bd (values).
	const Option kDiscArenaOptions[] =
	{
		{ kStrTeamSize, "teamplay", kOptionTeamSize },
		{ kStrFriendlyFire, "friendlyfire", kOptionYesNo },
		{ kStrSpectatorDiscs, "waitweaps", kOptionYesNo },
		{ kStrAutoAim, "autoaim", kOptionYesNo },
		{ kStrPointsPerMatch, "matchpoints", kOptionInt },
		{ kStrMatchesWonLimit, "fraglimit", kOptionInt },
		{ kStrTimeLimit, "timelimit", kOptionInt },
		{ kStrMatchTime, "matchtime", kOptionInt },
		{ kStrGamesPerMap, "gamespermap", kOptionInt },
		{ kStrMaxPing, "maxping", kOptionInt },
		{ kStrAirControl, "aircontrol", kOptionInt },
	};
	const Option kDiscTournamentOptions[] =
	{
		{ kStrTeamSize, "teamplay", kOptionTeamSize },
		{ kStrFriendlyFire, "friendlyfire", kOptionYesNo },
		{ kStrSpectatorDiscs, "waitweaps", kOptionYesNo },
		{ kStrAutoAim, "autoaim", kOptionYesNo },
		{ kStrPointsPerMatch, "matchpoints", kOptionInt },
		{ kStrMatchTime, "matchtime", kOptionInt },
		{ kStrGamesPerMap, "gamespermap", kOptionInt },
		{ kStrMaxPing, "maxping", kOptionInt },
		{ kStrAirControl, "aircontrol", kOptionInt },
	};
	const Option kLightCycleOptions[] =
	{
		{ kStrTeamSize, "teamplay", kOptionTeamSize },
		{ kStrCycleType, "cycletype", kOptionCycleType },
		{ kStrTrailLength, "traillength", kOptionTrailLength },
		{ kStrTotalRaces, "gamespermap", kOptionInt },
		{ kStrTotalPoints, "fraglimit", kOptionInt },
		{ kStrTotalTime, "timelimit", kOptionInt },
		{ kStrMaxPing, "maxping", kOptionInt },
		{ kStrDerezPoints, "killpoints", kOptionInt },
		{ kStrSelfDerezPoints, "deathpoints", kOptionNegative },
		{ kStrWinRacePoints, "winpoints", kOptionInt },
	};
	const Option kDerezOptions[] =
	{
		{ kStrAutoAim, "autoaim", kOptionYesNo },
		{ kStrDerezLimit, "fraglimit", kOptionInt },
		{ kStrTimeLimit, "timelimit", kOptionInt },
		{ kStrGamesPerMap, "gamespermap", kOptionInt },
		{ kStrMaxPing, "maxping", kOptionInt },
		{ kStrAirControl, "aircontrol", kOptionInt },
		{ kStrRunSpeed, "runspeed", kOptionInt },
	};
	const Option kTeamDerezOptions[] =
	{
		{ kStrTeamSize, "teamplay", kOptionTeamSize },
		{ kStrFriendlyFire, "friendlyfire", kOptionYesNo },
		{ kStrAutoAim, "autoaim", kOptionYesNo },
		{ kStrDerezLimit, "fraglimit", kOptionInt },
		{ kStrTimeLimit, "timelimit", kOptionInt },
		{ kStrGamesPerMap, "gamespermap", kOptionInt },
		{ kStrMaxPing, "maxping", kOptionInt },
		{ kStrAirControl, "aircontrol", kOptionInt },
		{ kStrRunSpeed, "runspeed", kOptionInt },
	};

	struct GameTypeEntry
	{
		uint8			nRetailType;
		int				nStr;
		const Option*	pOptions;
		int				nNumOptions;
	};
	const GameTypeEntry kGameTypes[] =
	{
		{ 4, kStrDerez, kDerezOptions, ARRAY_LEN(kDerezOptions) },
		{ 5, kStrDiscArena, kDiscArenaOptions, ARRAY_LEN(kDiscArenaOptions) },
		{ 6, kStrDiscTournament, kDiscTournamentOptions, ARRAY_LEN(kDiscTournamentOptions) },
		{ 7, kStrLightCycles, kLightCycleOptions, ARRAY_LEN(kLightCycleOptions) },
		{ 8, kStrTeamDerez, kTeamDerezOptions, ARRAY_LEN(kTeamDerezOptions) },
	};
	static_assert(ARRAY_LEN(kDiscArenaOptions) <= CScreenServerInfo::kMaxOptions, "kMaxOptions is too small");
	static_assert(ARRAY_LEN(kLightCycleOptions) <= CScreenServerInfo::kMaxOptions, "kMaxOptions is too small");

	// Retail CSHELL 0x101ec720 and 0x101ec72c. A value outside the table reads as the first entry.
	const int kCycleTypeStrings[] = { 9626, 9627, 9628 };
	const int kTrailLengthStrings[] = { 9668, 9669, 9670, 9671 };

	int PickString(const int* pStrings, int nCount, int nValue)
	{
		return pStrings[nValue >= 0 && nValue < nCount ? nValue : 0];
	}
}

CScreenServerInfo::CScreenServerInfo() : CBaseScreenJoin(kTabServerInfo)
{
	m_pNoServer = LTNULL;
	m_pPlayersHeader = LTNULL;
	m_pPlayers = LTNULL;
	memset(m_pOptions, 0, sizeof(m_pOptions));
	for (int i = 0; i < kNumRows; i++)
		m_pRows[i] = LTNULL;
}

LTBOOL CScreenServerInfo::Build()
{
	if (!CBaseScreenJoin::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;
	CreateRefreshButton(CMD_SI_REFRESH, kStrHelpRefresh, g_pLayoutMgr->GetScreenCustomPoint(eId, "RefreshPos"));

	LTIntPt leftPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "LeftColumnPos");
	LTIntPt rightPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "RightColumnPos");
	uint16 nLeftPlayerWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "LeftPlayerWidth");
	uint16 nRightPlayerWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "RightPlayerWidth");
	uint16 nLeftInfoWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "LeftInfoWidth");
	uint16 nRightInfoWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "RightInfoWidth");

	m_pNoServer = AddTextItem(RetailText(kStrNoServer).c_str(), LTNULL, LTNULL, leftPos, LTTRUE);
	m_pNoServer->Enable(LTFALSE);

	m_pPlayersHeader = AddColumnCtrl(LTNULL, LTNULL, leftPos, LTTRUE);
	m_pPlayersHeader->AddColumn(RetailText(kStrPlayers).c_str(), nLeftPlayerWidth);
	m_pPlayersHeader->AddColumn(" ", nRightPlayerWidth);
	m_pPlayersHeader->Enable(LTFALSE);
	m_pPlayers = AddList(LTIntPt(leftPos.x, leftPos.y + m_pPlayersHeader->GetBaseHeight()), (uint16)(GetPageBottom() - leftPos.y), LTTRUE,
		(uint16)(nLeftPlayerWidth + nRightPlayerWidth));

	LTIntPt rowPos = rightPos;
	for (int i = 0; i < kNumRows + kMaxOptions; i++)
	{
		CLTGUIColumnCtrl* pRow = AddColumnCtrl(LTNULL, LTNULL, rowPos, LTTRUE);
		pRow->AddColumn(i < kNumRows ? RetailText(kFixedStrings[i]).c_str() : " ", nLeftInfoWidth, LTTRUE);
		pRow->AddColumn(" ", nRightInfoWidth, LTTRUE);
		pRow->Enable(LTFALSE);
		rowPos.y += pRow->GetBaseHeight();
		if (i < kNumRows)
			m_pRows[i] = pRow;
		else
			m_pOptions[i - kNumRows] = pRow;
	}
	return LTTRUE;
}

std::string CScreenServerInfo::GetOptionText(const ServerQuery::Info& info, int nRetailType, int nOption)
{
	for (const GameTypeEntry& type : kGameTypes)
	{
		if (type.nRetailType != nRetailType || nOption >= type.nNumOptions)
			continue;
		const Option& option = type.pOptions[nOption];
		if (!info.Has(option.sKey))
			return RetailText(kStrNone);
		const int nValue = info.GetInt(option.sKey);
		switch (option.eKind)
		{
		case kOptionYesNo: return RetailText(nValue ? kStrYes : kStrNo);
		case kOptionTeamSize: return std::to_string(nValue ? nValue : 1);
		case kOptionNegative: return std::to_string(-nValue);
		case kOptionCycleType: return RetailText(PickString(kCycleTypeStrings, ARRAY_LEN(kCycleTypeStrings), nValue));
		case kOptionTrailLength: return RetailText(PickString(kTrailLengthStrings, ARRAY_LEN(kTrailLengthStrings), nValue));
		default: return std::to_string(nValue);
		}
	}
	return std::string();
}

void CScreenServerInfo::ShowServer()
{
	const JoinServer* pServer = GetSelectedServer();
	m_pNoServer->Show(pServer == LTNULL);
	m_pPlayersHeader->Show(pServer != LTNULL);
	m_pPlayers->Show(pServer != LTNULL);
	m_pPlayers->RemoveAll();
	for (int i = 0; i < kNumRows; i++)
		m_pRows[i]->Show(pServer != LTNULL);
	for (int i = 0; i < kMaxOptions; i++)
		m_pOptions[i]->Show(LTFALSE);
	UpdateJoinButton();
	if (!pServer)
		return;

	const ServerQuery::Info& info = pServer->info;
	char szPlayers[32];
	snprintf(szPlayers, sizeof(szPlayers), "(%u/%u)", pServer->nPlayers, pServer->nMaxPlayers);
	m_pPlayersHeader->SetString(1, szPlayers);
	const uint16 nNameWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt((eScreenID)m_nScreenID, "LeftPlayerWidth");
	const uint16 nScoreWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt((eScreenID)m_nScreenID, "RightPlayerWidth");
	for (const ServerQuery::Player& player : info.aPlayers)
	{
		CLTGUIColumnCtrl* pRow = CreateColumnCtrl(LTNULL, LTNULL);
		pRow->AddColumn(player.sName.empty() ? " " : player.sName.c_str(), nNameWidth, LTTRUE);
		pRow->AddColumn(std::to_string(player.nScore).c_str(), nScoreWidth, LTTRUE);
		pRow->Enable(LTFALSE);
		m_pPlayers->AddControl(pRow);
	}

	const std::string sNone = RetailText(kStrNone);
	m_pRows[kRowName]->SetString(1, pServer->sName.empty() ? " " : pServer->sName.c_str());
	m_pRows[kRowMap]->SetString(1, pServer->sMap.empty() ? sNone.c_str() : pServer->sMap.c_str());
	m_pRows[kRowLocked]->SetString(1, RetailText(pServer->bPassword ? kStrYes : kStrNo).c_str());
	m_pRows[kRowDedicated]->SetString(1, info.Has("dedicated") ? RetailText(info.GetInt("dedicated") ? kStrYes : kStrNo).c_str() : sNone.c_str());
	m_pRows[kRowGameType]->SetString(1, sNone.c_str());
	for (const GameTypeEntry& type : kGameTypes)
	{
		if (type.nRetailType != pServer->nGameType)
			continue;
		m_pRows[kRowGameType]->SetString(1, RetailText(type.nStr).c_str());
		// Without an answer to the server query, the type comes from the engine query and there are no options.
		for (int i = 0; i < type.nNumOptions && !info.aPairs.empty(); i++)
		{
			m_pOptions[i]->SetString(0, RetailText(type.pOptions[i].nStr).c_str());
			m_pOptions[i]->SetString(1, GetOptionText(info, type.nRetailType, i).c_str());
			m_pOptions[i]->Show(LTTRUE);
		}
	}
}

void CScreenServerInfo::OnServersChanged()
{
	ShowServer();
}

void CScreenServerInfo::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
		ShowServer();
	CBaseScreenJoin::OnFocus(bFocus);
}

uint32 CScreenServerInfo::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_SI_REFRESH)
	{
		const JoinServer* pServer = GetSelectedServer();
		// Retail CSHELL 0x10080dca asks this server only.
		if (pServer)
		{
			StartServerQuery(*pServer);
			LockRefresh();
		}
		ShowServer();
		return 1;
	}
	return CBaseScreenJoin::OnCommand(dwCommand, dwParam1, dwParam2);
}
