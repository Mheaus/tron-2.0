// ----------------------------------------------------------------------- //
//
// MODULE  : ClientMsgGate.h
//
// PURPOSE : Checks the messages of the remote players of a multiplayer game before the server uses them
//
// ----------------------------------------------------------------------- //

#ifndef __CLIENT_MSG_GATE_H__
#define __CLIENT_MSG_GATE_H__

#include "ltengineobjects.h"

class CPlayerObj;
class CWeapon;
struct WeaponFireInfo;

namespace ClientMsgGate
{
	// The host player and a game of one player are not limited.
	bool IsRemotePlayer(HCLIENT hClient);

	// False: the message is refused and logged. The game goes on.
	bool Allows(HCLIENT hSender, uint8 nMessage);
	bool AllowsObjectMessage(HCLIENT hSender, CPlayerObj* pPlayer, HOBJECT hTarget, uint32 nMessage);

	// Distance from the player object of the server to the box of an object, or to a point.
	const float kReach = 600.0f;
	bool IsInReach(CPlayerObj* pPlayer, HOBJECT hTarget);
	bool IsNear(CPlayerObj* pPlayer, const LTVector& vPos, float fMax);

	// Puts the values of a shot inside what the weapon of the player can do. False: the shot is not possible.
	bool CheckFire(HCLIENT hSender, CPlayerObj* pPlayer, CWeapon* pWeapon, WeaponFireInfo& info);

	// One line in the console for each refusal, at most a few a second.
	void LogRefusal(HCLIENT hSender, const char* pszFormat, ...);
}

#endif // __CLIENT_MSG_GATE_H__
