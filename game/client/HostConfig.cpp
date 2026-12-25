// ----------------------------------------------------------------------- //
//
// MODULE  : HostConfig.cpp
//
// PURPOSE : Server configurations of the host screens (ServerData\<name>.txt)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HostConfig.h"
#include "butemgr.h"
#include "NetDefs.h"
#include "ProfileMgr.h"
#include "TronMissionButeMgr.h"
#include "ClientMultiplayerMgr.h"
#include "MissionMgr.h"
#include "GameClientShell.h"

#include <algorithm>
#include <filesystem>
#include <stdio.h>

namespace
{
#ifdef __LINUX
	const char* const kServerDataDir = "ServerData/";
#else
	const char* const kServerDataDir = "ServerData\\";
#endif
	const char* const kServerDataExt = ".txt";
	const char* const kSettings = "Settings";

	// Retail defaults (the configuration constructor in CSHELL.DLL).
	const uint8 kDefaultBandwidth = 3;
}

CHostConfig& GetHostConfig()
{
	static CHostConfig s_Config;
	return s_Config;
}

CHostConfig::CHostConfig()
{
	m_pBute = LTNULL;
	SetDefaults();
}

CHostConfig::~CHostConfig()
{
	delete m_pBute;
}

void CHostConfig::SetDefaults()
{
	CUserProfile* pProfile = g_pProfileMgr ? g_pProfileMgr->GetCurrentProfile() : LTNULL;
	m_sServerName = pProfile ? pProfile->m_ServerGameOptions.GetSessionName() : "";
	m_sPassword = "";
	m_nGameType = kHostGameDiscArena;
	m_nPort = DEFAULT_PORT;
	m_nBandwidth = kDefaultBandwidth;
	m_nBandwidthCustom = g_BandwidthServer[kDefaultBandwidth];
	m_bLocked = false;
	m_bDedicated = false;
	m_bLANOnly = false;
}

std::string CHostConfig::GetFileName(const char* sName)
{
	return std::string(kServerDataDir) + sName + kServerDataExt;
}

void CHostConfig::GetNames(std::vector<std::string>& names)
{
	names.clear();
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(kServerDataDir, ec))
	{
		std::string sFile = entry.path().filename().string();
		size_t nExtLen = strlen(kServerDataExt);
		if (entry.is_regular_file(ec) && sFile.size() > nExtLen &&
			stricmp(sFile.c_str() + sFile.size() - nExtLen, kServerDataExt) == 0)
		{
			names.push_back(sFile.substr(0, sFile.size() - nExtLen));
		}
	}
	std::sort(names.begin(), names.end());
}

bool CHostConfig::Load(const char* sName)
{
	SetDefaults();
	delete m_pBute;
	m_pBute = LTNULL;
	m_sName = sName ? sName : "";
	if (m_sName.empty())
		return false;

	std::string sFile = GetFileName(m_sName.c_str());
	m_pBute = debug_new(CButeMgr);
	if (!m_pBute->Parse(sFile.c_str()))
	{
		g_pLTClient->CPrint("HostConfig: cannot read %s. The configuration has the default values.", sFile.c_str());
		delete m_pBute;
		m_pBute = LTNULL;
		return false;
	}

	m_sServerName = m_pBute->GetString(kSettings, "ServerName", m_sServerName.c_str());
	m_sPassword = m_pBute->GetString(kSettings, "Password", m_sPassword.c_str());
	m_nGameType = (uint8)m_pBute->GetInt(kSettings, "GameType", m_nGameType);
	m_nPort = (uint16)m_pBute->GetInt(kSettings, "Port", m_nPort);
	m_nBandwidth = (uint8)m_pBute->GetInt(kSettings, "Bandwidth", m_nBandwidth);
	m_nBandwidthCustom = (uint16)m_pBute->GetInt(kSettings, "BandwidthCustom", m_nBandwidthCustom);
	m_bLocked = m_pBute->GetInt(kSettings, "Locked", m_bLocked) != 0;
	m_bDedicated = m_pBute->GetInt(kSettings, "Dedicated", m_bDedicated) != 0;
	m_bLANOnly = m_pBute->GetInt(kSettings, "LANOnly", m_bLANOnly) != 0;
	if (m_nBandwidth > eBandwidth_Custom)
	{
		g_pLTClient->CPrint("HostConfig: %s has Bandwidth %d. The value is now %d.", sFile.c_str(), m_nBandwidth, kDefaultBandwidth);
		m_nBandwidth = kDefaultBandwidth;
	}
	return true;
}

bool CHostConfig::Save()
{
	if (!m_pBute)
		return false;

	m_pBute->SetString(kSettings, "ServerName", m_sServerName.c_str());
	m_pBute->SetString(kSettings, "Password", m_sPassword.c_str());
	m_pBute->SetInt(kSettings, "GameType", m_nGameType);
	m_pBute->SetInt(kSettings, "Port", m_nPort);
	m_pBute->SetInt(kSettings, "Bandwidth", m_nBandwidth);
	m_pBute->SetInt(kSettings, "BandwidthCustom", m_nBandwidthCustom);
	m_pBute->SetInt(kSettings, "Locked", m_bLocked);
	m_pBute->SetInt(kSettings, "Dedicated", m_bDedicated);
	m_pBute->SetInt(kSettings, "LANOnly", m_bLANOnly);

	std::string sFile = GetFileName(m_sName.c_str());
	if (!m_pBute->Save(sFile.c_str()))
	{
		g_pLTClient->CPrint("HostConfig: cannot write %s.", sFile.c_str());
		return false;
	}
	return true;
}

bool CHostConfig::Create(const char* sName)
{
	if (!sName || !sName[0])
		return false;

	std::error_code ec;
	std::filesystem::create_directory(kServerDataDir, ec);
	std::string sFile = GetFileName(sName);
	if (std::filesystem::exists(sFile, ec))
	{
		g_pLTClient->CPrint("HostConfig: %s exists. It is not created again.", sFile.c_str());
		return Load(sName);
	}
	FILE* pFile = fopen(sFile.c_str(), "w");
	if (!pFile)
	{
		g_pLTClient->CPrint("HostConfig: cannot create %s.", sFile.c_str());
		return false;
	}
	fprintf(pFile, "[%s]\n", kSettings);
	fclose(pFile);

	Load(sName);
	return Save();
}

bool CHostConfig::Rename(const char* sNewName)
{
	if (m_sName.empty() || !sNewName || !sNewName[0])
		return false;

	std::error_code ec;
	std::string sNewFile = GetFileName(sNewName);
	if (std::filesystem::exists(sNewFile, ec))
	{
		g_pLTClient->CPrint("HostConfig: %s exists. The configuration keeps its name.", sNewFile.c_str());
		return false;
	}
	Save();
	std::filesystem::rename(GetFileName(m_sName.c_str()), sNewFile, ec);
	if (ec)
	{
		g_pLTClient->CPrint("HostConfig: cannot rename %s: %s", m_sName.c_str(), ec.message().c_str());
		return false;
	}
	return Load(sNewName);
}

bool CHostConfig::Delete()
{
	if (m_sName.empty())
		return false;

	std::error_code ec;
	std::string sFile = GetFileName(m_sName.c_str());
	delete m_pBute;
	m_pBute = LTNULL;
	if (!std::filesystem::remove(sFile, ec))
	{
		g_pLTClient->CPrint("HostConfig: cannot delete %s.", sFile.c_str());
		return false;
	}
	m_sName.clear();
	SetDefaults();
	return true;
}

int CHostConfig::GetInt(const char* sSection, const char* sKey, int nDefault)
{
	return m_pBute ? m_pBute->GetInt(sSection, sKey, nDefault) : nDefault;
}

void CHostConfig::SetInt(const char* sSection, const char* sKey, int nValue)
{
	if (m_pBute)
		m_pBute->SetInt(sSection, sKey, nValue);
}

std::string CHostConfig::GetString(const char* sSection, const char* sKey, const char* sDefault)
{
	return m_pBute ? std::string(m_pBute->GetString(sSection, sKey, sDefault)) : std::string(sDefault);
}

void CHostConfig::SetString(const char* sSection, const char* sKey, const char* sValue)
{
	if (m_pBute)
		m_pBute->SetString(sSection, sKey, sValue);
}

void CHostConfig::GetMaps(const char* sSection, std::vector<std::string>& maps)
{
	maps.clear();
	if (!m_pBute)
		return;
	char szKey[16];
	for (uint32 i = 0; ; i++)
	{
		sprintf(szKey, "Map%02d", i);
		if (!m_pBute->Exist(sSection, szKey))
			break;
		const char* sMap = m_pBute->GetString(sSection, szKey, "");
		if (sMap && sMap[0])
			maps.push_back(sMap);
	}
}

void CHostConfig::SetMaps(const char* sSection, const std::vector<std::string>& maps)
{
	if (!m_pBute)
		return;
	if (maps.size() > kMaxSavedMaps)
		g_pLTClient->CPrint("HostConfig: %s has %d maps. Retail saves the first %d.", sSection, (int)maps.size(), kMaxSavedMaps);
	char szKey[16];
	for (uint32 i = 0; i < kMaxSavedMaps; i++)
	{
		sprintf(szKey, "Map%02d", i);
		m_pBute->SetString(sSection, szKey, i < maps.size() ? maps[i].c_str() : "");
	}
}

const char* GetHostGameSection(uint8 nHostGameType)
{
	switch (nHostGameType)
	{
	case kHostGameDeathmatch: return "Deathmatch";
	case kHostGameDiscTournament: return "DiscTournament";
	case kHostGameLightCycles: return "LightCycles";
	case kHostGameTeamDeathmatch: return "TeamDeathmatch";
	default: return "DiscArena";
	}
}

// Retail CSHELL 0x100dfb40 reads these keys of [DiscArena] and [DiscTournament] into the option blocks.
// TournamentMode is not read back in retail: the tournament is always single elimination.
static void ReadDiscArenaOptions(CHostConfig& config, const char* sSection, bool bTournament, DiscArenaGameOptions& da)
{
	da.Clear();
	if (bTournament)
		da.nPreGameDelay = 30;
	da.nMaxPlayers = (uint8)config.GetInt(sSection, "MaxPlayers", da.nMaxPlayers);
	da.nMaxTeamSize = (uint8)config.GetInt(sSection, "MaxTeamSize", da.nMaxTeamSize);
	da.bFriendlyFire = config.GetInt(sSection, "FriendlyFire", da.bFriendlyFire) > 0;
	da.bDiscsInSpectator = config.GetInt(sSection, "DiscsInSpectator", da.bDiscsInSpectator) > 0;
	da.bAllowAutoAim = config.GetInt(sSection, "AllowAutoAim", da.bAllowAutoAim) > 0;
	da.nPointsPerMatch = (uint8)config.GetInt(sSection, "PointsPerMatch", da.nPointsPerMatch);
	da.nMatchTimeLimit = (uint8)config.GetInt(sSection, "MatchTimeLimit", da.nMatchTimeLimit);
	if (bTournament)
		da.nTeamsToStart = (uint8)config.GetInt(sSection, "TeamsToStart", da.nTeamsToStart);
	else
	{
		da.nWinLimit = (uint8)config.GetInt(sSection, "WinLimit", da.nWinLimit);
		da.nTimeLimit = (uint8)config.GetInt(sSection, "TimeLimit", da.nTimeLimit);
	}
	da.nGamesPerMap = (uint8)config.GetInt(sSection, "GamesPerMap", da.nGamesPerMap);
	da.nPreGameDelay = (uint8)config.GetInt(sSection, "PreGameDelay", da.nPreGameDelay);
	da.nMaxPing = (uint16)config.GetInt(sSection, "MaxPing", da.nMaxPing);
	da.nAirControl = (uint8)config.GetInt(sSection, "AirControl", da.nAirControl);
	g_pLTClient->CPrint("HostConfig %s: team size %d, max players %d, %d points per match, match time %d min, pre-game delay %d s.",
		config.GetName().c_str(), (int)da.nMaxTeamSize, (int)da.nMaxPlayers, (int)da.nPointsPerMatch, (int)da.nMatchTimeLimit, (int)da.nPreGameDelay);
}

// Retail CSHELL 0x100e0383 reads these keys into the light cycle option block. The bute sections ignore the case,
// so the retail sections Lightcycles (MaxPlayers, maps) and LightCycles (the other keys) are one section.
static void ReadLightCycleOptions(CHostConfig& config, const char* sSection, LightCycleMPGameOptions& lc)
{
	lc.Clear();
	lc.nMaxPlayers = (uint8)config.GetInt(sSection, "MaxPlayers", lc.nMaxPlayers);
	lc.nMaxTeamSize = (uint8)config.GetInt(sSection, "MaxTeamSize", lc.nMaxTeamSize);
	lc.nTrailLength = (uint32)config.GetInt(sSection, "TrailLength", lc.nTrailLength);
	lc.nGameSpeed = (uint32)config.GetInt(sSection, "GameSpeed", lc.nGameSpeed);
	lc.nAllowedCycleType = (uint32)config.GetInt(sSection, "AllowedCycleType", lc.nAllowedCycleType);
	lc.nWaitForPlayersTime = (uint8)config.GetInt(sSection, "WaitForPlayersTime", lc.nWaitForPlayersTime);
	lc.nTotalRaces = (uint8)config.GetInt(sSection, "TotalRaces", lc.nTotalRaces);
	lc.nTotalPoints = (uint16)config.GetInt(sSection, "TotalPoints", lc.nTotalPoints);
	lc.nTotalTime = (uint16)config.GetInt(sSection, "TotalTime", lc.nTotalTime);
	lc.nMaxPing = (uint16)config.GetInt(sSection, "MaxPing", lc.nMaxPing);

	// The bit order of the retail mask (CSHELL 0x100df5d8..0x100df6da), the order of LightCyclePowerupType.
	static const char* const s_aszPowerupKeys[] =
	{
		"PowerupAllowShield", "PowerupAllowTurbo", "PowerupAllowTrailSpike", "PowerupAllowMissile",
		"PowerupAllowWallExtender", "PowerupAllowTurboCurse", "PowerupAllowGrab", "PowerupAllowTrailReset",
		"PowerupAllowForceUse",
	};
	lc.nPowerups = 0;
	for (uint32 i = 0; i < sizeof(s_aszPowerupKeys) / sizeof(s_aszPowerupKeys[0]); i++)
	{
		if (config.GetInt(sSection, s_aszPowerupKeys[i], 1) > 0)
			lc.nPowerups |= (1u << i);
	}

	lc.nKillPointValue = (int8)config.GetInt(sSection, "KillPointValue", lc.nKillPointValue);
	lc.nSelfKillPointValue = (int8)config.GetInt(sSection, "SelfKillPointValue", lc.nSelfKillPointValue);
	lc.nWinRacePointValue = (int8)config.GetInt(sSection, "WinRacePointValue", lc.nWinRacePointValue);
	g_pLTClient->CPrint("HostConfig %s: light cycles, team size %d, max players %d, %d races, %d points, %d min, speed %u, trail %u, powerups 0x%x, points kill %d self %d win %d.",
		config.GetName().c_str(), (int)lc.nMaxTeamSize, (int)lc.nMaxPlayers, (int)lc.nTotalRaces, (int)lc.nTotalPoints, (int)lc.nTotalTime,
		lc.nGameSpeed, lc.nTrailLength, lc.nPowerups, (int)lc.nKillPointValue, (int)lc.nSelfKillPointValue, (int)lc.nWinRacePointValue);
}

static const char* const kTeamColorKeys[] = { "Team1Color", "Team2Color" };

bool HasDifferentTeamColors(CHostConfig& config)
{
	if (config.m_nGameType != kHostGameTeamDeathmatch)
		return true;
	const DerezGameOptions defaults;
	const char* sSection = GetHostGameSection(config.m_nGameType);
	return config.GetInt(sSection, kTeamColorKeys[0], defaults.nTeamColor[0]) != config.GetInt(sSection, kTeamColorKeys[1], defaults.nTeamColor[1]);
}

// The keys that [Deathmatch] and [TeamDeathmatch] share. The team keys are read for Team Derez only.
static void ReadDerezRules(CHostConfig& config, const char* sSection, bool bTeams, DerezGameOptions& derez)
{
	derez.Clear();
	derez.nMaxPlayers = (uint8)config.GetInt(sSection, "MaxPlayers", derez.nMaxPlayers);
	derez.bAllowAutoAim = config.GetInt(sSection, "AllowAutoAim", derez.bAllowAutoAim) > 0;
	derez.nWinLimit = (uint8)config.GetInt(sSection, "WinLimit", derez.nWinLimit);
	derez.nTimeLimit = (uint8)config.GetInt(sSection, "TimeLimit", derez.nTimeLimit);
	derez.nGamesPerMap = (uint8)config.GetInt(sSection, "GamesPerMap", derez.nGamesPerMap);
	derez.nPreGameDelay = (uint8)config.GetInt(sSection, "PreGameDelay", derez.nPreGameDelay);
	derez.nMaxPing = (uint16)config.GetInt(sSection, "MaxPing", derez.nMaxPing);
	derez.nAirControl = (uint8)config.GetInt(sSection, "AirControl", derez.nAirControl);
	g_pLTClient->CPrint("HostConfig %s: derez limit %d, time limit %d min, %d games per map, pre-game delay %d s, max ping %d, air control %d.", config.GetName().c_str(),
		(int)derez.nWinLimit, (int)derez.nTimeLimit, (int)derez.nGamesPerMap, (int)derez.nPreGameDelay, (int)derez.nMaxPing, (int)derez.nAirControl);
	if (!bTeams)
		return;

	derez.nMaxTeamSize = (uint8)config.GetInt(sSection, "MaxTeamSize", derez.nMaxTeamSize);
	static const char* const s_aszNameKeys[] = { "Team1Name", "Team2Name" };
	for (int i = 0; i < 2; i++)
	{
		derez.sTeamName[i] = config.GetString(sSection, s_aszNameKeys[i], "");
		derez.nTeamColor[i] = (uint8)config.GetInt(sSection, kTeamColorKeys[i], derez.nTeamColor[i]);
	}
	g_pLTClient->CPrint("HostConfig %s: team size %d, teams %d \"%s\" and %d \"%s\".", config.GetName().c_str(), (int)derez.nMaxTeamSize,
		(int)derez.nTeamColor[0], derez.sTeamName[0].c_str(), (int)derez.nTeamColor[1], derez.sTeamName[1].c_str());
}

// Retail CSHELL 0x100e0383 reads these [Deathmatch] keys, with the defaults of CSHELL 0x100dee0f.
// WinLimit is the derez limit (CRES 3711, 3712).
static void ReadDerezOptions(CHostConfig& config, const char* sSection, DMGameOptions& dm)
{
	dm.m_nMaxPlayers = (uint8)config.GetInt(sSection, "MaxPlayers", 16);
	dm.m_nRunSpeed = (uint8)config.GetInt(sSection, "RunSpeed", 120);
	dm.m_nScoreLimit = (uint8)config.GetInt(sSection, "WinLimit", 10);
	dm.m_nTimeLimit = (uint8)config.GetInt(sSection, "TimeLimit", 5);
	dm.m_nRounds = (uint8)config.GetInt(sSection, "GamesPerMap", 1);
}

// Retail CSHELL 0x100e0b56 reads these [TeamDeathmatch] keys, with the defaults of CSHELL 0x100def56.
static void ReadTeamDerezOptions(CHostConfig& config, const char* sSection, TeamDMGameOptions& tdm)
{
	tdm.m_nMaxPlayers = (uint8)config.GetInt(sSection, "MaxPlayers", 16);
	tdm.m_bFriendlyFire = config.GetInt(sSection, "FriendlyFire", 0) > 0;
	tdm.m_nRunSpeed = (uint8)config.GetInt(sSection, "RunSpeed", 120);
	tdm.m_nScoreLimit = (uint8)config.GetInt(sSection, "WinLimit", 10);
	tdm.m_nTimeLimit = (uint8)config.GetInt(sSection, "TimeLimit", 5);
	tdm.m_nRounds = (uint8)config.GetInt(sSection, "GamesPerMap", 1);
}

bool SetupHostGame(const CHostConfig& config, ServerGameOptions& options)
{
	switch (config.m_nGameType)
	{
	case kHostGameDeathmatch: options.m_eGameType = eGameTypeDeathmatch; break;
	case kHostGameDiscArena: options.m_eGameType = eGameTypeDiscArena; break;
	case kHostGameDiscTournament: options.m_eGameType = eGameTypeDiscTournament; break;
	case kHostGameLightCycles: options.m_eGameType = eGameTypeMultiplayerLightcycles; break;
	case kHostGameTeamDeathmatch: options.m_eGameType = eGameTypeTeamDeathmatch; break;
	default:
		g_pLTClient->CPrint("HostConfig %s: game type %d is not a retail multiplayer type.", config.GetName().c_str(), config.m_nGameType);
		return false;
	}

	// GetMaps reads the bute file only; the configuration does not change.
	const char* sSection = GetHostGameSection(config.m_nGameType);
	const_cast<CHostConfig&>(config).GetMaps(sSection, options.m_lstMaps);
	if (options.m_lstMaps.empty())
	{
		g_pLTClient->CPrint("HostConfig %s: [%s] has no map. The game cannot start.", config.GetName().c_str(), sSection);
		return false;
	}
	if (options.m_eGameType == eGameTypeDiscArena || options.m_eGameType == eGameTypeDiscTournament)
		ReadDiscArenaOptions(const_cast<CHostConfig&>(config), sSection, options.m_eGameType == eGameTypeDiscTournament, options.m_DiscArena);
	if (options.m_eGameType == eGameTypeMultiplayerLightcycles)
		ReadLightCycleOptions(const_cast<CHostConfig&>(config), sSection, options.m_LightCycleMP);
	if (options.m_eGameType == eGameTypeDeathmatch)
	{
		ReadDerezOptions(const_cast<CHostConfig&>(config), sSection, options.GetDeathmatch());
		ReadDerezRules(const_cast<CHostConfig&>(config), sSection, false, options.m_Derez);
	}
	if (options.m_eGameType == eGameTypeTeamDeathmatch)
	{
		ReadTeamDerezOptions(const_cast<CHostConfig&>(config), sSection, options.GetTeamDeathmatch());
		ReadDerezRules(const_cast<CHostConfig&>(config), sSection, true, options.m_Derez);
	}
	options.SetCampaignName(DEFAULT_CAMPAIGN);
	return g_pTronMissionButeMgr->InitMultiplayer(options.m_lstMaps);
}

bool LaunchHostGame(const CHostConfig& config)
{
	CUserProfile* pProfile = g_pProfileMgr->GetCurrentProfile();
	if (!pProfile)
		return false;
	ServerGameOptions& options = pProfile->m_ServerGameOptions;
	if (!SetupHostGame(config, options))
		return false;

	options.SetSessionName(config.m_sServerName.c_str());
	options.m_sPassword = config.m_sPassword;
	options.m_bUsePassword = !config.m_sPassword.empty();
	options.m_nPort = config.m_nPort;
	options.m_bLANOnly = config.m_bLANOnly;
	g_pGameClientShell->SetGameType(options.m_eGameType);
	g_pLTClient->CPrint("HostConfig %s: host %s on port %d, %d maps, first %s.", config.GetName().c_str(),
		GameTypeToString(options.m_eGameType), options.m_nPort, (int)options.m_lstMaps.size(), options.m_lstMaps[0].c_str());

	if (!g_pClientMultiplayerMgr->SetupServerHost(options.m_nPort, options.m_bLANOnly))
		return false;
	return !!g_pMissionMgr->StartGameNew();
}
