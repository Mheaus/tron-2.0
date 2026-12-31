// ----------------------------------------------------------------------- //
//
// MODULE  : ClientMsgRules.h
//
// PURPOSE : What a remote player may send to the server of a multiplayer game.
//           Rules only, without the engine: tests/ClientMsgRules tests them.
//
// ----------------------------------------------------------------------- //

#ifndef __CLIENT_MSG_RULES_H__
#define __CLIENT_MSG_RULES_H__

#include "MsgIDs.h"

#include <cmath>
#include <cstdint>

namespace ClientMsgRules
{
	// Only the player of the host sends these: level start, options, console, cheats, pause, save and tools.
	// The windows of bins, core dumps and decisions, the search and the gadget targets work for one player only.
	inline bool IsHostOnly(uint8_t nMessage)
	{
		switch (nMessage)
		{
			case MID_START_GAME:
			case MID_START_LEVEL:
			case MID_MULTIPLAYER_OPTIONS:
			case MID_PLAYER_CHEAT:
			case MID_PLAYER_TELEPORT:
			case MID_GAME_PAUSE:
			case MID_GAME_UNPAUSE:
			case MID_CONSOLE_TRIGGER:
			case MID_CONSOLE_COMMAND:
			case MID_CONSOLE_CLIENTFX:
			case MID_DIFFICULTY:
			case MID_STIMULUS:
			case MID_RENDER_STIMULUS:
			case MID_OBJECT_ALPHA:
			case MID_ADD_GOAL:
			case MID_REMOVE_GOAL:
			case MID_SAVE_GAME:
			case MID_LOAD_GAME:
			case MID_PERFORMANCE:
			case MID_DECISION:
			case MID_SEARCH:
			case MID_GADGETTARGET:
				return true;
			default:
				return false;
		}
	}

	// A normal client sends these on its own. The server leaves them out without a line in the log.
	inline bool IsQuietRefusal(uint8_t nMessage)
	{
		return nMessage == MID_PERFORMANCE || nMessage == MID_DIFFICULTY || nMessage == MID_GAME_PAUSE || nMessage == MID_GAME_UNPAUSE;
	}

	// Before the version, the files and the password are checked, a player only loads and stands.
	inline bool IsAllowedBeforeHandshake(uint8_t nMessage)
	{
		switch (nMessage)
		{
			case MID_HANDSHAKE:
			case MID_CLIENT_LOADED:
			case MID_PLAYER_UPDATE:
			case MID_EXIT_LEVEL:
			case MID_SAVE_DATA:
			case MID_CLIENT_READY_FOR_AUTOLOAD:
				return true;
			default:
				return false;
		}
	}

	enum ObjectMessage
	{
		kObjectMessage_Refused,
		kObjectMessage_OwnPlayer,	// only to the player object of the sender
		kObjectMessage_InReach,		// only to an object near the sender
		kObjectMessage_Any			// a question
	};

	// The messages that the client sends to an object. An object takes many more, from other objects.
	inline ObjectMessage GetObjectMessage(uint32_t nMessage)
	{
		switch (nMessage)
		{
			case MID_UTILITY_SUBROUTINE:
			case MID_CONTINUOUS_FIRE_RELEASE:
				return kObjectMessage_OwnPlayer;
			case MID_STOP_ENERGY_TRANSFER:
			case MID_ENERGY_TRANSFER_COMPLETE:
			case MID_OPTIMIZE:
				return kObjectMessage_InReach;
			case MID_QUERY_TARGET_PROPERTIES:
			case MID_SFX_MESSAGE:
				return kObjectMessage_Any;
			default:
				return kObjectMessage_Refused;
		}
	}

	// The parts of MID_PROJECTILE from a client. The others come from the projectile: MPROJ_RETURNED gives ammunition.
	inline bool IsClientProjectileMessage(uint8_t nSub)
	{
		switch (nSub)
		{
			case MPROJ_UPDATE_POINT_TARGET:
			case MPROJ_UPDATE_OBJECT_TARGET:
			case MPROJ_UPDATE_CONTROL_LINE:
			case MPROJ_RETURN:
			case MPROJ_START_SWAT_BLOCK:
			case MPROJ_START_HOLD_BLOCK:
			case MPROJ_END_HOLD_BLOCK:
			case MPROJ_STOP_CONTROL:
			case MPROJ_PRANKSTER_DETONATE:
				return true;
			default:
				return false;
		}
	}

	// Not a number and infinity fail too.
	inline bool InRange(float fValue, float fMin, float fMax) { return fValue >= fMin && fValue <= fMax; }

	inline float LimitTo(float fValue, float fMin, float fMax, float fDefault)
	{
		if (!std::isfinite(fValue))
			return fDefault;
		return fValue < fMin ? fMin : (fValue > fMax ? fMax : fValue);
	}

	// The client clock follows the server clock. A shot keeps its time inside this window, so that a client that
	// sends invented times does not shoot faster.
	const int32_t kShotLate = 2000;
	const int32_t kShotEarly = 500;
	inline uint32_t LimitShotTime(uint32_t nShotMS, uint32_t nServerMS)
	{
		const int32_t nOffset = (int32_t)(nShotMS - nServerMS);
		if (nOffset > kShotEarly)
			return nServerMS + kShotEarly;
		if (nOffset < -kShotLate)
			return nServerMS > (uint32_t)kShotLate ? nServerMS - kShotLate : 0;
		return nShotMS;
	}
}

#endif // __CLIENT_MSG_RULES_H__
