// The colours of the disc game players: [MultiplayerModels] of Attributes\ModelButes.txt. The colour ids are the retail team ids.

#ifndef __TRON_PLAYER_COLOR_H__
#define __TRON_PLAYER_COLOR_H__

#include "ltbasetypes.h"

struct WEAPON;

// The coloured version of a player disc ammo in the disc games (retail 0x1014af1e..0x1014b0cf). Without one, returns nAmmoId.
int TronPlayerDiscAmmo( HOBJECT hOwner, int nAmmoId );

// The ammo of the weapon behind a coloured shot (retail 0x10036229 and 0x1003c410). It gives the speed of the disc and the
// ammo that the owner gets back. For all other shots, returns nAmmoId.
int TronPlayerWeaponAmmo( HOBJECT hOwner, int nWeaponId, int nAmmoId );

// The skin of the disc in the hand of a player in the disc games (retail 0x100785d0), or NULL for the skin of the weapon.
const char* TronPlayerDiscSkin( HOBJECT hOwner, const WEAPON* pWeapon );

#endif // __TRON_PLAYER_COLOR_H__
