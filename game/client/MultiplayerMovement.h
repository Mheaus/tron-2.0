// ----------------------------------------------------------------------- //
//
// MODULE  : MultiplayerMovement.h
//
// PURPOSE : The movement values that the host of a multiplayer game sets on the clients
//
// ----------------------------------------------------------------------- //

#ifndef __MULTIPLAYER_MOVEMENT_H__
#define __MULTIPLAYER_MOVEMENT_H__

#include "ltbasetypes.h"

// The values stay until the player leaves the world.
namespace MultiplayerMovement
{
	void	SetAirControl(uint8 nPercent);
	void	SetDerezFallHeights();
	void	Restore();
}

#endif // __MULTIPLAYER_MOVEMENT_H__
