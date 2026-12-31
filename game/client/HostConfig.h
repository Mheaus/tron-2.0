// ----------------------------------------------------------------------- //
//
// MODULE  : HostConfig.h
//
// PURPOSE : Server configurations of the host screens (ServerData\<name>.txt)
//
// ----------------------------------------------------------------------- //

#ifndef __HOST_CONFIG_H__
#define __HOST_CONFIG_H__

#include "ltbasetypes.h"
#include "NetDefs.h"
#include <string>
#include <vector>

class CButeMgr;

// Retail game type values of the [Settings] GameType key.
enum HostGameType
{
	kHostGameDeathmatch = 4,
	kHostGameDiscArena = 5,
	kHostGameDiscTournament = 6,
	kHostGameLightCycles = 7,
	kHostGameTeamDeathmatch = 8,
};

// The retail cycle order of the bandwidth presets, as values of the port BandwidthSettings.
extern const uint8 g_kaHostBandwidthPresets[eBandwidth_Custom];

// One retail server configuration. The file keeps the sections that the port does not read.
class CHostConfig
{
public:
	CHostConfig();
	~CHostConfig();

	// Fills names with the configurations in ServerData, sorted.
	static void	GetNames(std::vector<std::string>& names);

	// Reads the configuration sName. If the file is missing, the values are the retail defaults.
	bool		Load(const char* sName);
	bool		Save();

	bool		Create(const char* sName);
	bool		Rename(const char* sNewName);
	bool		Delete();

	const std::string& GetName() const { return m_sName; }

	// A key of a game type section. Without a configuration file, Get returns nDefault.
	int			GetInt(const char* sSection, const char* sKey, int nDefault);
	void		SetInt(const char* sSection, const char* sKey, int nValue);
	std::string	GetString(const char* sSection, const char* sKey, const char* sDefault);
	void		SetString(const char* sSection, const char* sKey, const char* sValue);

	// The maps of a game type section: the keys Map00, Map01... up to the first missing key.
	void		GetMaps(const char* sSection, std::vector<std::string>& maps);
	// Retail writes kMaxSavedMaps keys. The keys after the last map are empty.
	void		SetMaps(const char* sSection, const std::vector<std::string>& maps);
	static const uint32 kMaxSavedMaps = 32;

	std::string	m_sServerName;
	std::string	m_sPassword;
	uint8		m_nGameType;
	uint16		m_nPort;
	uint8		m_nBandwidth;
	uint16		m_nBandwidthCustom;
	bool		m_bLocked;
	bool		m_bDedicated;
	bool		m_bLANOnly;

private:
	void		SetDefaults();
	static std::string GetFileName(const char* sName);

	std::string	m_sName;
	CButeMgr*	m_pBute;
};

CHostConfig& GetHostConfig();

class ServerGameOptions;

// Sets the game type and the worlds of options from the configuration, and fills the client mission list.
// The section of the maps is the game type name. Returns false with a log line if the game cannot start.
bool SetupHostGame(const CHostConfig& config, ServerGameOptions& options);
const char* GetHostGameSection(uint8 nHostGameType);
// Retail CRES 3726: the two team colours of Team Derez must be different.
bool HasDifferentTeamColors(CHostConfig& config);
// Starts a hosted game of the configuration. Returns false with a log line if it cannot start.
bool LaunchHostGame(const CHostConfig& config);

#endif
