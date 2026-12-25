#ifndef __TRON_PLAYER_SKIN_H__
#define __TRON_PLAYER_SKIN_H__

struct WEAPON;

// Retail CSHELL 0x101298b0: gives the first person hands and disc the colour of the local player.
void	SetTronHandSkins(const WEAPON* pWeapon, ObjectCreateStruct& ocs);
// Call it after a team message, because the first person model exists before the team is known.
void	UpdateTronHandSkins();

#endif // __TRON_PLAYER_SKIN_H__
