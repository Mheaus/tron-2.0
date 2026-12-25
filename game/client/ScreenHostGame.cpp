// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostGame.cpp
//
// PURPOSE : Game tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenHostGame.h"
#include "HostConfig.h"
#include "ScreenCommands.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrYes = 53,
		kStrNo = 54,
		kStrDiscArena = 3921,
		kStrDiscTournament = 3922,
		kStrLightCycles = 3923,
		kStrDerez = 3700,
		kStrTeamDerez = 3701,
		kStrTeamSettings = 3724,
		kStrGameType = 3930,
		kStrHelpGameType = 3931,
	};

	enum
	{
		CMD_HG_GAME_TYPE = CMD_CUSTOM + 1,
		CMD_HG_POWERUPS,
		CMD_HG_TEAM_SETTINGS,
		CMD_HG_TEAM1_NAME,
		CMD_HG_TEAM2_NAME,
	};

	// Retail bar width of the sliders.
	const int kSliderWidth = 50;

	struct HostOption
	{
		int			nStr;		// The help text is the next string.
		bool		bToggle;
		int			nMin;
		int			nMax;
		const char*	sKey;
		int			nDefault;
		int			nStep;
		int			nCycleFirst;	// If it is not 0, a cycle of the strings nCycleFirst..nCycleFirst + nMax.
	};

	// The retail controls of the Disc Arena, Disc Tournament, Derez and Team Derez pages (CScreenHostGame::Build;
	// Derez CSHELL 0x10063440..0x10063a30, Team Derez from 0x10063a37),
	// the retail keys of the configuration sections and the retail defaults (Derez and Team Derez: CSHELL 0x100dee0f..0x100def99).
	const HostOption kOptions[CScreenHostGame::kNumGroups][CScreenHostGame::kMaxOptions] =
	{
		{
			{ 3924, false, 2, 16,  "MaxPlayers",       8, 1 },
			{ 3926, false, 1, 4,   "MaxTeamSize",      2, 1 },
			{ 3928, true,  0, 1,   "FriendlyFire",     0, 1 },
			{ 3982, true,  0, 1,   "DiscsInSpectator", 1, 1 },
			{ 3989, true,  0, 1,   "AllowAutoAim",     1, 1 },
			{ 3958, false, 1, 5,   "PointsPerMatch",   3, 1 },
			{ 3960, false, 1, 60,  "MatchTimeLimit",   5, 1 },
			{ 3962, false, 1, 100, "WinLimit",         5, 1 },
			{ 3964, false, 0, 120, "TimeLimit",        20, 1 },
			{ 3966, false, 1, 20,  "GamesPerMap",      1, 1 },
			{ 3968, false, 0, 120, "PreGameDelay",     0, 1 },
			{ 9908, false, 0, 1000, "MaxPing",         0, 1 },
			{ 3970, false, 0, 100, "AirControl",       50, 1 },
		},
		{
			{ 3924, false, 2, 16,  "MaxPlayers",       8, 1 },
			{ 3926, false, 1, 4,   "MaxTeamSize",      2, 1 },
			{ 3928, true,  0, 1,   "FriendlyFire",     0, 1 },
			{ 3982, true,  0, 1,   "DiscsInSpectator", 1, 1 },
			{ 3989, true,  0, 1,   "AllowAutoAim",     1, 1 },
			{ 3958, false, 1, 5,   "PointsPerMatch",   3, 1 },
			{ 3960, false, 1, 60,  "MatchTimeLimit",   5, 1 },
			{ 3980, false, 2, 16,  "TeamsToStart",     2, 1 },
			{ 3976, false, 1, 20,  "GamesPerMap",      1, 1 },
			{ 3978, false, 0, 120, "PreGameDelay",     30, 1 },
			{ 9908, false, 0, 1000, "MaxPing",         0, 1 },
			{ 3970, false, 0, 100, "AirControl",       50, 1 },
			{ 0 },
		},
		{
			{ 3707, false, 1, 16,   "MaxPlayers",   16, 1 },
			{ 3989, true,  0, 1,    "AllowAutoAim", 1, 1 },
			{ 3711, false, 1, 100,  "WinLimit",     10, 1 },
			{ 3964, false, 0, 120,  "TimeLimit",    5, 1 },
			{ 3966, false, 1, 20,   "GamesPerMap",  1, 1 },
			{ 3968, false, 0, 120,  "PreGameDelay", 0, 5 },
			{ 9908, false, 0, 1000, "MaxPing",      0, 50 },
			{ 3970, false, 0, 100,  "AirControl",   50, 5 },
			{ 3705, false, 100, 150, "RunSpeed",    120, 5 },
			{ 0 },
		},
		{
			{ 3707, false, 1, 16,   "MaxPlayers",   16, 1 },
			{ 3926, false, 1, 8,    "MaxTeamSize",  8, 1 },
			{ 3928, true,  0, 1,    "FriendlyFire", 0, 1 },
			{ 3989, true,  0, 1,    "AllowAutoAim", 1, 1 },
			{ 3711, false, 1, 100,  "WinLimit",     10, 1 },
			{ 3964, false, 0, 120,  "TimeLimit",    5, 1 },
			{ 3966, false, 1, 20,   "GamesPerMap",  1, 1 },
			{ 3968, false, 0, 120,  "PreGameDelay", 0, 5 },
			{ 9908, false, 0, 1000, "MaxPing",      0, 50 },
			{ 3970, false, 0, 100,  "AirControl",   50, 5 },
			{ 3705, false, 100, 150, "RunSpeed",    120, 5 },
			{ 0 },
		},
		{
			{ 3924, false, 2, 8,     "MaxPlayers",         8, 1 },
			{ 3926, false, 1, 4,     "MaxTeamSize",        2, 1 },
			{ 9624, false, 0, 2,     "AllowedCycleType",   0, 1, 9626 },
			{ 9646, false, 0, 3,     "GameSpeed",          1, 1, 9664 },
			{ 9648, false, 0, 3,     "TrailLength",        1, 1, 9668 },
			{ 9900, false, 10, 60,   "WaitForPlayersTime", 10, 5 },
			{ 9902, false, 0, 50,    "TotalRaces",         5, 1 },
			{ 9904, false, 0, 996,   "TotalPoints",        0, 6 },
			{ 9906, false, 0, 60,    "TotalTime",          0, 1 },
			{ 9908, false, 50, 1000, "MaxPing",            80, 10 },
			{ 9914, false, 0, 100,   "KillPointValue",     1, 1 },
			{ 9916, false, -100, 0,  "SelfKillPointValue", -1, 1 },
			{ 9918, false, 0, 100,   "WinRacePointValue",  6, 1 },
		},
	};

	const char* const kSections[CScreenHostGame::kNumGroups] = { "DiscArena", "DiscTournament", "Deathmatch", "TeamDeathmatch", "LightCycles" };

	// The retail Light Cycles page (CSHELL 0x100624c3..0x10063370) has the Powerups button (CRES 9910) and a list of these toggles.
	// The bits are the bits of LightCycleMPGameOptions::nPowerups.
	struct PowerupOption
	{
		int			nStr;
		const char*	sKey;
		int			nBit;
	};
	const PowerupOption kPowerups[CScreenHostGame::kNumPowerups] =
	{
		{ 9600, "PowerupAllowShield", 0 },
		{ 9602, "PowerupAllowTurbo", 1 },
		{ 9604, "PowerupAllowTrailSpike", 2 },
		{ 9606, "PowerupAllowMissile", 3 },
		{ 9608, "PowerupAllowTurboCurse", 5 },
		{ 9610, "PowerupAllowGrab", 6 },
		{ 9612, "PowerupAllowTrailReset", 7 },
		{ 9614, "PowerupAllowForceUse", 8 },
		{ 9590, "PowerupAllowWallExtender", 4 },
	};
	const int kStrPowerups = 9910;

	// Retail Team Derez button 3724 (CSHELL 0x100641bf) opens the team names 3716, 3717 (help 3718, 3719) and the colours 3720, 3721.
	const int kStrTeamName1 = 3716;
	const int kStrTeamHelp1 = 3718;
	const char* const kTeamNameKeys[2] = { "Team1Name", "Team2Name" };
	const int kStrTeamColor1 = 3720;
	const int kStrTeamColorHelp1 = 3722;
	const char* const kTeamColorKeys[2] = { "Team1Color", "Team2Color" };
	const uint8 kTeamColorDefaults[2] = { 0, 2 };
	const int kNumTeamColors = 8;
	const int kStrFirstTeam = 3350;
	// The retail value column of the host pages.
	const int kTeamNameWidth = 160;

	void TeamNameCallBack(int nTeam, LTBOOL bReturn, void* pData)
	{
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		if (!bReturn || !pData || pMgr->GetCurrentScreenID() != SCREEN_ID_HOST_GAME)
			return;
		((CScreenHostGame*)pMgr->GetScreenFromID(SCREEN_ID_HOST_GAME))->SetTeamName(nTeam, (const char*)pData);
	}
	void Team1NameCallBack(LTBOOL bReturn, void* pData) { TeamNameCallBack(0, bReturn, pData); }
	void Team2NameCallBack(LTBOOL bReturn, void* pData) { TeamNameCallBack(1, bReturn, pData); }

	// Retail CSHELL 0x10061309..0x100613a3: the entries of the game type cycle, in this order.
	const uint8 kGameTypes[] = { kHostGameDiscArena, kHostGameDiscTournament, kHostGameLightCycles, kHostGameDeathmatch, kHostGameTeamDeathmatch };
	// The option page of each entry.
	const int kGameTypeGroups[] = { CScreenHostGame::kGroupDiscArena, CScreenHostGame::kGroupDiscTournament, CScreenHostGame::kGroupLightCycles,
		CScreenHostGame::kGroupDerez, CScreenHostGame::kGroupTeamDerez };
}

CScreenHostGame::CScreenHostGame() : CBaseScreenHost(kTabGame)
{
	m_pGameType = LTNULL;
	m_nGameType = 0;
	memset(m_pControls, 0, sizeof(m_pControls));
	memset(m_nValues, 0, sizeof(m_nValues));
	memset(m_bValues, 0, sizeof(m_bValues));
	memset(m_nCycleValues, 0, sizeof(m_nCycleValues));
	m_pPowerupsButton = LTNULL;
	memset(m_pPowerups, 0, sizeof(m_pPowerups));
	memset(m_bPowerups, 0, sizeof(m_bPowerups));
	m_bShowPowerups = false;
	m_pTeamSettingsButton = LTNULL;
	m_pTeamNames[0] = m_pTeamNames[1] = LTNULL;
	m_pTeamColors[0] = m_pTeamColors[1] = LTNULL;
	m_nTeamColors[0] = kTeamColorDefaults[0];
	m_nTeamColors[1] = kTeamColorDefaults[1];
	m_bShowTeamSettings = false;
}

LTBOOL CScreenHostGame::Build()
{
	if (!CBaseScreenHost::Build())
		return LTFALSE;

	int nColumn = GetColumnWidth();
	m_pGameType = AddCycle(RetailText(kStrGameType).c_str(), kStrHelpGameType, nColumn, &m_nGameType);
	UseRetailHelp(kStrHelpGameType);
	m_pGameType->AddString(RetailText(kStrDiscArena).c_str());
	m_pGameType->AddString(RetailText(kStrDiscTournament).c_str());
	m_pGameType->AddString(RetailText(kStrLightCycles).c_str());
	m_pGameType->AddString(RetailText(kStrDerez).c_str());
	m_pGameType->AddString(RetailText(kStrTeamDerez).c_str());
	m_pGameType->NotifyOnChange(CMD_HG_GAME_TYPE, this);

	// Retail puts the pages of the game types at the same place.
	LTIntPt pagePos = m_nextPos;
	for (int g = 0; g < kNumGroups; g++)
	{
		m_nextPos = pagePos;
		for (int i = 0; i < kMaxOptions && kOptions[g][i].nStr; i++)
		{
			const HostOption& option = kOptions[g][i];
			UseRetailHelp(option.nStr + 1);
			if (option.nCycleFirst)
			{
				CLTGUICycleCtrl* pCycle = AddCycle(RetailText(option.nStr).c_str(), option.nStr + 1, nColumn, &m_nCycleValues[g][i]);
				for (int s = 0; s <= option.nMax; s++)
					pCycle->AddString(RetailText(option.nCycleFirst + s).c_str());
				m_pControls[g][i] = pCycle;
			}
			else if (option.bToggle)
			{
				CLTGUIToggle* pToggle = AddToggle(RetailText(option.nStr).c_str(), option.nStr + 1, nColumn, &m_bValues[g][i]);
				pToggle->SetOnString(RetailText(kStrYes).c_str());
				pToggle->SetOffString(RetailText(kStrNo).c_str());
				m_pControls[g][i] = pToggle;
			}
			else
			{
				CLTGUISlider* pSlider = AddSlider(RetailText(option.nStr).c_str(), option.nStr + 1, nColumn, kSliderWidth, -1, &m_nValues[g][i]);
				pSlider->SetSliderRange(option.nMin, option.nMax);
				pSlider->SetSliderIncrement(option.nStep);
				pSlider->SetNumericDisplay(LTTRUE);
				m_pControls[g][i] = pSlider;
			}
		}
	}

	UseRetailHelp(kStrPowerups + 1);
	m_pPowerupsButton = AddTextItem(RetailText(kStrPowerups).c_str(), CMD_HG_POWERUPS, kStrPowerups + 1);
	m_nextPos.y = m_pPowerupsButton->GetBasePos().y;
	UseRetailHelp(kStrTeamSettings + 1);
	m_pTeamSettingsButton = AddTextItem(RetailText(kStrTeamSettings).c_str(), CMD_HG_TEAM_SETTINGS, kStrTeamSettings + 1);
	m_nextPos = pagePos;
	for (int t = 0; t < 2; t++)
	{
		UseRetailHelp(kStrTeamHelp1 + t);
		m_pTeamNames[t] = AddColumnCtrl(CMD_HG_TEAM1_NAME + t, kStrTeamHelp1 + t);
		m_pTeamNames[t]->AddColumn(RetailText(kStrTeamName1 + t).c_str(), nColumn);
		m_pTeamNames[t]->AddColumn(" ", kTeamNameWidth, LTTRUE);
		// Retail shows "Color: <name>" (3501) from its colour table. The port shows the name of the team that the colour gives.
		UseRetailHelp(kStrTeamColorHelp1 + t);
		m_pTeamColors[t] = AddCycle(RetailText(kStrTeamColor1 + t).c_str(), kStrTeamColorHelp1 + t, nColumn, &m_nTeamColors[t]);
		for (int c = 0; c < kNumTeamColors; c++)
			m_pTeamColors[t]->AddString(RetailText(kStrFirstTeam + c).c_str());
	}
	m_nextPos = pagePos;
	for (int p = 0; p < kNumPowerups; p++)
	{
		UseRetailHelp(kPowerups[p].nStr + 1);
		m_pPowerups[p] = AddToggle(RetailText(kPowerups[p].nStr).c_str(), kPowerups[p].nStr + 1, nColumn, &m_bPowerups[p]);
		m_pPowerups[p]->SetOnString(RetailText(kStrYes).c_str());
		m_pPowerups[p]->SetOffString(RetailText(kStrNo).c_str());
	}
	return LTTRUE;
}

void CScreenHostGame::ShowGroup()
{
	int nGroup = m_nGameType < ARRAY_LEN(kGameTypeGroups) ? kGameTypeGroups[m_nGameType] : -1;
	const bool bPowerups = m_bShowPowerups && nGroup == kGroupLightCycles;
	const bool bTeamSettings = m_bShowTeamSettings && nGroup == kGroupTeamDerez;
	for (int g = 0; g < kNumGroups; g++)
	{
		for (int i = 0; i < kMaxOptions; i++)
		{
			if (m_pControls[g][i])
				m_pControls[g][i]->Show(g == nGroup && !bPowerups && !bTeamSettings);
		}
	}
	m_pPowerupsButton->Show(nGroup == kGroupLightCycles);
	for (int p = 0; p < kNumPowerups; p++)
		m_pPowerups[p]->Show(bPowerups);
	m_pTeamSettingsButton->Show(nGroup == kGroupTeamDerez);
	for (int t = 0; t < 2; t++)
	{
		m_pTeamNames[t]->Show(bTeamSettings);
		m_pTeamColors[t]->Show(bTeamSettings);
	}
}

void CScreenHostGame::LoadTab()
{
	CHostConfig& config = GetHostConfig();
	m_nGameType = 0;
	for (int t = 0; t < (int)ARRAY_LEN(kGameTypes); t++)
	{
		if (config.m_nGameType == kGameTypes[t])
			m_nGameType = (uint8)t;
	}
	for (int g = 0; g < kNumGroups; g++)
	{
		for (int i = 0; i < kMaxOptions && kOptions[g][i].nStr; i++)
		{
			const HostOption& option = kOptions[g][i];
			int nValue = config.GetInt(kSections[g], option.sKey, option.nDefault);
			if (nValue < option.nMin || nValue > option.nMax)
			{
				g_pLTClient->CPrint("HostGame: %s %s is %d, outside %d..%d. It is now %d.", kSections[g], option.sKey, nValue, option.nMin, option.nMax, option.nDefault);
				nValue = option.nDefault;
			}
			m_nValues[g][i] = nValue;
			m_bValues[g][i] = nValue != 0;
			m_nCycleValues[g][i] = (uint8)nValue;
		}
	}
	for (int p = 0; p < kNumPowerups; p++)
		m_bPowerups[p] = config.GetInt(kSections[kGroupLightCycles], kPowerups[p].sKey, 1) > 0;
	m_bShowPowerups = false;
	m_bShowTeamSettings = false;
	for (int t = 0; t < 2; t++)
	{
		m_sTeamNames[t] = config.GetString(kSections[kGroupTeamDerez], kTeamNameKeys[t], "");
		m_pTeamNames[t]->SetString(1, m_sTeamNames[t].empty() ? " " : m_sTeamNames[t].c_str());
		const int nColor = config.GetInt(kSections[kGroupTeamDerez], kTeamColorKeys[t], kTeamColorDefaults[t]);
		m_nTeamColors[t] = (nColor >= 0 && nColor < kNumTeamColors) ? (uint8)nColor : kTeamColorDefaults[t];
	}
	UpdateData(LTFALSE);
	ShowGroup();
}

void CScreenHostGame::SaveTab()
{
	CHostConfig& config = GetHostConfig();
	config.m_nGameType = kGameTypes[m_nGameType < ARRAY_LEN(kGameTypes) ? m_nGameType : 0];
	for (int g = 0; g < kNumGroups; g++)
	{
		for (int i = 0; i < kMaxOptions && kOptions[g][i].nStr; i++)
		{
			const HostOption& option = kOptions[g][i];
			int nValue = m_nValues[g][i];
			if (option.nCycleFirst)
				nValue = m_nCycleValues[g][i];
			else if (option.bToggle)
				nValue = m_bValues[g][i] ? 1 : 0;
			config.SetInt(kSections[g], option.sKey, nValue);
		}
	}
	for (int p = 0; p < kNumPowerups; p++)
		config.SetInt(kSections[kGroupLightCycles], kPowerups[p].sKey, m_bPowerups[p] ? 1 : 0);
	for (int t = 0; t < 2; t++)
	{
		config.SetString(kSections[kGroupTeamDerez], kTeamNameKeys[t], m_sTeamNames[t].c_str());
		config.SetInt(kSections[kGroupTeamDerez], kTeamColorKeys[t], m_nTeamColors[t]);
	}
}

void CScreenHostGame::ShowTeamNameEdit(int nTeam)
{
	MBCreate mb;
	mb.eType = LTMB_EDIT;
	mb.pFn = nTeam == 0 ? Team1NameCallBack : Team2NameCallBack;
	mb.pString = m_sTeamNames[nTeam].c_str();
	mb.nMaxChars = MAX_PLAYER_NAME;
	g_pInterfaceMgr->ShowMessageBox(RetailText(kStrTeamName1 + nTeam).c_str(), &mb);
}

void CScreenHostGame::SetTeamName(int nTeam, const char* sName)
{
	m_sTeamNames[nTeam] = sName;
	m_pTeamNames[nTeam]->SetString(1, m_sTeamNames[nTeam].empty() ? " " : sName);
}

uint32 CScreenHostGame::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_HG_GAME_TYPE)
	{
		// UpdateData(LTFALSE) in LoadTab sends this command. Read only the game type,
		// because the sliders after it do not have the new values yet.
		m_pGameType->UpdateData(LTTRUE);
		GetHostConfig().m_nGameType = kGameTypes[m_nGameType < ARRAY_LEN(kGameTypes) ? m_nGameType : 0];
		m_bShowPowerups = false;
		m_bShowTeamSettings = false;
		ShowGroup();
		UpdateInfoTexts();
		return 1;
	}
	if (dwCommand == CMD_HG_POWERUPS)
	{
		UpdateData(LTTRUE);
		m_bShowPowerups = !m_bShowPowerups;
		ShowGroup();
		return 1;
	}
	if (dwCommand == CMD_HG_TEAM_SETTINGS)
	{
		UpdateData(LTTRUE);
		m_bShowTeamSettings = !m_bShowTeamSettings;
		ShowGroup();
		return 1;
	}
	if (dwCommand == CMD_HG_TEAM1_NAME || dwCommand == CMD_HG_TEAM2_NAME)
	{
		ShowTeamNameEdit(dwCommand == CMD_HG_TEAM1_NAME ? 0 : 1);
		return 1;
	}
	return CBaseScreenHost::OnCommand(dwCommand, dwParam1, dwParam2);
}
