// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleShared.h
//
// PURPOSE : Light cycle values that the client and the server share
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_SHARED_H__
#define __LIGHT_CYCLE_SHARED_H__

#include "MsgIDs.h"
#include "ContainerCodes.h"

// Sub-messages of MID_LIGHT_CYCLE_INFO. MsgIDs.h defines 1 to 3:
//   LCI_ADD_CYCLIST     S->C  object, color id, start point
//   LCI_REMOVE_CYCLIST  S->C  object
//   LCI_DEREZ_CYCLIST   S->C  object, crash point
#define LCI_TRAIL_CORNER			4	// S->C object, point. C->S point of a player turn.
#define LCI_TRAIL_START				5	// C->S first point of the player trail
#define LCI_CRASH					6	// C->S the player cycle hit a wall at a point
#define LCI_RACE_REPLY				7	// C->S bool: true retries the race, false skips it
#define LCI_RACE_SKIP				8	// S->C bool: a RACETRIGGERNO target exists
#define LCI_POWERUP_SHOW			9	// S->C object, powerup type, bool shown
#define LCI_POWERUP_GIVE			10	// S->C powerup type: the player cycle picks it up

// Powerup types in the order of the [Powerup<n>] sections of LightCycles.txt.
enum LightCyclePowerupType
{
	kLCPowerup_Shield = 0,
	kLCPowerup_Turbo,
	kLCPowerup_TrailSpike,
	kLCPowerup_Missile,
	kLCPowerup_WallExtender,
	kLCPowerup_TurboCurse,
	kLCPowerup_Grab,
	kLCPowerup_TrailReset,
	kLCPowerup_ForceUse,
	kLCPowerup_Random,
	kLCPowerup_Count,
	kLCPowerup_None = 0xff,
};

// Names of the level property Type, and of the ClientFX WORLDS_LCPowerup_<name>_pickup, _touch and _active.
static const char* const g_aszLCPowerupNames[kLCPowerup_Count] =
{
	"Shield", "Turbo", "TrailSpike", "Missile", "WallExtender", "TurboCurse", "Grab", "TrailReset", "ForceUse", "Random",
};

// The trail points are on the floor under the cycle. The wall goes up from there.
#define LIGHTCYCLE_WALL_HEIGHT		80.0f

// Two walls on different floors do not touch if their heights differ by more than this.
#define LIGHTCYCLE_WALL_LEVEL_DIFF	LIGHTCYCLE_WALL_HEIGHT

// Container codes of LightCycleSpeedZone and LightCycleSlowZone, above the codes of ContainerCodes.h.
const ContainerCode CC_LIGHTCYCLE_SPEEDZONE	= (ContainerCode)100;
const ContainerCode CC_LIGHTCYCLE_SLOWZONE	= (ContainerCode)101;

#define LIGHTCYCLE_PLAYER_COLOR			"LightCycleBlue"
#define LIGHTCYCLE_PLAYER_SUPER_COLOR	"LightCycleBlueSuper"

#endif // __LIGHT_CYCLE_SHARED_H__
