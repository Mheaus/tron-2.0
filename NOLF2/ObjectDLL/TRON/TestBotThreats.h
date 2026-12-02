#ifndef __TEST_BOT_THREATS_H__
#define __TEST_BOT_THREATS_H__

#include <string>

class CPlayerObj;

// The fight data of the test bot, from the retail AI state on the server. One line for each item:
//  E <name> <x y z> <vx vy vz> <half height> <distance> <los> <targets the player> <can shoot the player>
//    <health> <max health> <attack ranged min> <attack ranged max> <weapon>
//    <AI weapon type: 1 ranged, 2 melee, 3 thrown> <range status of the brain for that weapon: 0 ok, 1 too close, 2 too far, -1 no target>
//    <attack thrown min> <attack thrown max> <attack melee max> <AI burst interval min> <max> <ammo damage>
//    <ammo area damage radius> <projectile speed, 0 for a vector or melee weapon> <AI state>
//  P <x y z> <vx vy vz> <firer> <weapon>    a projectile of an AI near the player
//  H <name> <x y z> <class> <health> <energy>  a core dump or a patch routine, with what it gives now (-1: no end)
//  C <name> <x y z>                         a cover node that no hostile AI sees (Cover request only)
namespace TestBotThreats
{
	std::string	Describe(CPlayerObj* pPlayer, float fRadius);
	std::string	DescribeCover(CPlayerObj* pPlayer, float fRadius);
	// The retail data of each hostile AI: template, brain (attack ranges, dodge, block, cover times), weapon, ammo, goal set and goals.
	std::string	DescribeAIData(CPlayerObj* pPlayer, float fRadius);
}

#endif
