// ----------------------------------------------------------------------- //
//
// MODULE  : DerezGameOptions.h
//
// PURPOSE : The options of the retail Derez and Team Derez games.
//
// ----------------------------------------------------------------------- //

#ifndef __DEREZ_GAME_OPTIONS_H__
#define __DEREZ_GAME_OPTIONS_H__

#include "ltbasetypes.h"
#include <string>

// Retail has a Derez block (+0xbb..+0xc4) and a Team Derez block (+0xd4..+0xfc) with these fields; the defaults are
// those of CSHELL 0x100dee0f. The port keeps one block: the host fills it for its game type.
struct DerezGameOptions
{
	DerezGameOptions() { Clear(); }

	void Clear()
	{
		nMaxPlayers = 16;
		nMaxTeamSize = 8;
		bAllowAutoAim = true;
		nWinLimit = 10;
		nTimeLimit = 5;
		nGamesPerMap = 1;
		nPreGameDelay = 0;
		nMaxPing = 0;
		nAirControl = 50;
		nTeamColor[0] = 0;
		nTeamColor[1] = 2;
		sTeamName[0].clear();
		sTeamName[1].clear();
	}

	uint8	nMaxPlayers;
	uint8	nMaxTeamSize;		// Team Derez only.
	bool	bAllowAutoAim;
	uint8	nWinLimit;			// The derezzes of one player that end the game.
	uint8	nTimeLimit;			// Minutes, 0 is no limit.
	uint8	nGamesPerMap;
	uint8	nPreGameDelay;		// Seconds.
	uint16	nMaxPing;			// 0 is no limit.
	uint8	nAirControl;		// Percent.
	uint8	nTeamColor[2];		// Team Derez only: the ids of the two teams (CRES 3350 + id).
	std::string	sTeamName[2];	// Team Derez only: the names of the host, empty by default.
};

#endif // __DEREZ_GAME_OPTIONS_H__
