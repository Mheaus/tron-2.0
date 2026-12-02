#ifndef __TEST_BOT_THREATS_H__
#define __TEST_BOT_THREATS_H__

#include <string>

class CPlayerObj;

// The fight data of the test bot, from the retail AI state on the server. One line for each item:
//  E <name> <x y z> <vx vy vz> <half height> <distance> <los> <targets the player> <can shoot the player>
//    <health> <max health> <attack ranged min> <attack ranged max> <weapon>
//  P <x y z> <vx vy vz> <firer>             a projectile of a hostile AI near the player
//  H <name> <x y z> <class>                 a core dump or a patch routine
//  C <name> <x y z>                         a cover node that no hostile AI sees (Cover request only)
namespace TestBotThreats
{
	std::string	Describe(CPlayerObj* pPlayer, float fRadius);
	std::string	DescribeCover(CPlayerObj* pPlayer, float fRadius);
}

#endif
