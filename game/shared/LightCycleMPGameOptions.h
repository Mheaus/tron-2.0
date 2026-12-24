#ifndef __LIGHT_CYCLE_MP_GAME_OPTIONS_H__
#define __LIGHT_CYCLE_MP_GAME_OPTIONS_H__

#include "ltbasetypes.h"
#include <string>

// The multiplayer light cycle game (retail game type 7), from the [LightCycles] section of a server configuration.
// The defaults are the retail defaults (CSHELL 0x100dee0f).
struct LightCycleMPGameOptions
{
	LightCycleMPGameOptions() { Clear(); }

	void Clear()
	{
		nMaxPlayers = 16;
		nMaxTeamSize = 2;
		nAllowedCycleType = 0;
		nGameSpeed = 1;
		nTrailLength = 1;
		nWaitForPlayersTime = 0;
		nTotalRaces = 5;
		nTotalPoints = 0;
		nTotalTime = 0;
		nMaxPing = 80;
		nPowerups = 0xffffffff;
		nKillPointValue = 1;
		nSelfKillPointValue = -1;
		nWinRacePointValue = 6;
		sSessionName.clear();
	}

	uint8	nMaxPlayers;
	uint8	nMaxTeamSize;
	uint32	nAllowedCycleType;	// Retail rules +0x70: the cycle types that the players can ride.
	uint32	nGameSpeed;			// [GameSpeedScalars] ValueN.
	uint32	nTrailLength;		// [TrailLengthValues] ValueN.
	uint8	nWaitForPlayersTime;// Seconds.
	uint8	nTotalRaces;		// 0 is no limit.
	uint16	nTotalPoints;		// 0 is no limit.
	uint16	nTotalTime;			// Minutes, 0 is no limit.
	uint16	nMaxPing;			// 0 is no limit.
	uint32	nPowerups;			// Bit N: powerup type N can show.
	int8	nKillPointValue;
	int8	nSelfKillPointValue;
	int8	nWinRacePointValue;
	std::string	sSessionName;
};

#endif // __LIGHT_CYCLE_MP_GAME_OPTIONS_H__
