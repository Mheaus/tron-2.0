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
	};

	const char* const kSections[CScreenHostGame::kNumGroups] = { "DiscArena", "DiscTournament", "Deathmatch", "TeamDeathmatch" };

	// Retail CSHELL 0x10061309..0x100613a3: the entries of the game type cycle, in this order.
	const uint8 kGameTypes[] = { kHostGameDiscArena, kHostGameDiscTournament, kHostGameLightCycles, kHostGameDeathmatch, kHostGameTeamDeathmatch };
	// The option page of each entry, or -1.
	const int kGameTypeGroups[] = { CScreenHostGame::kGroupDiscArena, CScreenHostGame::kGroupDiscTournament, -1,
		CScreenHostGame::kGroupDerez, CScreenHostGame::kGroupTeamDerez };
}

CScreenHostGame::CScreenHostGame() : CBaseScreenHost(kTabGame)
{
	m_pGameType = LTNULL;
	m_nGameType = 0;
	memset(m_pControls, 0, sizeof(m_pControls));
	memset(m_nValues, 0, sizeof(m_nValues));
	memset(m_bValues, 0, sizeof(m_bValues));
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
			if (option.bToggle)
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
	return LTTRUE;
}

void CScreenHostGame::ShowGroup()
{
	int nGroup = m_nGameType < ARRAY_LEN(kGameTypeGroups) ? kGameTypeGroups[m_nGameType] : -1;
	if (nGroup < 0)
	{
		static bool s_bLogged = false;
		if (!s_bLogged)
			g_pLTClient->CPrint("HostGame: the light cycle page (cycle types, races, powerups, points) is not ported. The game uses the [LightCycles] values of the server file.");
		s_bLogged = true;
	}
	for (int g = 0; g < kNumGroups; g++)
	{
		for (int i = 0; i < kMaxOptions; i++)
		{
			if (m_pControls[g][i])
				m_pControls[g][i]->Show(g == nGroup);
		}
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
		}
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
			config.SetInt(kSections[g], option.sKey, option.bToggle ? (m_bValues[g][i] ? 1 : 0) : m_nValues[g][i]);
		}
	}
}

uint32 CScreenHostGame::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_HG_GAME_TYPE)
	{
		// UpdateData(LTFALSE) in LoadTab sends this command. Read only the game type,
		// because the sliders after it do not have the new values yet.
		m_pGameType->UpdateData(LTTRUE);
		GetHostConfig().m_nGameType = kGameTypes[m_nGameType < ARRAY_LEN(kGameTypes) ? m_nGameType : 0];
		ShowGroup();
		UpdateInfoTexts();
		return 1;
	}
	return CBaseScreenHost::OnCommand(dwCommand, dwParam1, dwParam2);
}
