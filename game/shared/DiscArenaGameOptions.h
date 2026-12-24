// ----------------------------------------------------------------------- //
//
// MODULE  : DiscArenaGameOptions.h
//
// PURPOSE : The options of the retail Disc Arena and Disc Tournament games.
//
// ----------------------------------------------------------------------- //

#ifndef __DISC_ARENA_GAME_OPTIONS_H__
#define __DISC_ARENA_GAME_OPTIONS_H__

#include "ltbasetypes.h"
#include <string>

// The retail ServerGameOptions has one block for each game (Disc Tournament at +0x50, Disc Arena at +0x70).
// The retail client fills the blocks from the [DiscArena] and [DiscTournament] keys (CSHELL 0x100dfb40);
// the defaults are those of CSHELL 0x100deb40. The port keeps one block: the host fills it for its game type.
struct DiscArenaGameOptions
{
	DiscArenaGameOptions() { Clear(); }

	void Clear()
	{
		nMaxPlayers = 8;
		nMaxTeamSize = 2;
		bFriendlyFire = false;
		bDiscsInSpectator = true;
		bAllowAutoAim = true;
		nPointsPerMatch = 3;
		nMatchTimeLimit = 5;
		nWinLimit = 5;
		nTimeLimit = 20;
		nTeamsToStart = 2;
		nGamesPerMap = 1;
		nPreGameDelay = 0;
		nMaxPing = 0;
		nAirControl = 50;
		sSessionName.clear();
	}

	uint8	nMaxPlayers;
	uint8	nMaxTeamSize;
	bool	bFriendlyFire;
	bool	bDiscsInSpectator;
	bool	bAllowAutoAim;
	uint8	nPointsPerMatch;
	uint8	nMatchTimeLimit;	// Minutes.
	uint8	nWinLimit;			// Disc Arena only: the match wins that end the game.
	uint8	nTimeLimit;			// Disc Arena only: minutes, 0 is no limit.
	uint8	nTeamsToStart;		// Disc Tournament only.
	uint8	nGamesPerMap;
	uint8	nPreGameDelay;		// Seconds. Retail default 0 for Disc Arena, 30 for Disc Tournament.
	uint16	nMaxPing;			// 0 is no limit.
	uint8	nAirControl;		// Percent.
	std::string	sSessionName;
};

#endif // __DISC_ARENA_GAME_OPTIONS_H__
