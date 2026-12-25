// ----------------------------------------------------------------------- //
//
// MODULE  : MPRulesHelpers.h
//
// PURPOSE : Start point rotation and countdown ticks that the retail Disc Arena and Derez rules share
//
// ----------------------------------------------------------------------- //

#ifndef __MP_RULES_HELPERS_H__
#define __MP_RULES_HELPERS_H__

#include "ltbasetypes.h"
#include <vector>

class ArenaStartPoint;
class CPlayerObj;

// The rotation index moves by one at each call. The search takes the first point after it that no other player
// blocks, and the last point tried if all are blocked.
ArenaStartPoint* PickRotatingStartPoint(const std::vector<ArenaStartPoint*>& lstPoints, uint32& nIndex, CPlayerObj* pPlayer);

// A countdown message goes out at each whole step before fTime: the next of these times after now and after fFloor.
float NextCountdownTick(float fTime, float fStep, float fFloor);

#endif // __MP_RULES_HELPERS_H__
