// HealthZone: a volume of the retail Disc Arena worlds (ClassDef 0x102c6a3c of the gamep5 OBJECT.LTO, parent VolumeBrush).
// Retail replaces the container physics (0x10020e00). Its damage part (0x10021019..0x10021285) acts only on
// characters, under conditions on their hit points (+0x448, 0x100de3e0) that are not read yet.
// The port uses the VolumeBrush physics: the Damage property damages all the contents.
#ifndef __HEALTH_ZONE_H__
#define __HEALTH_ZONE_H__

#include "VolumeBrush.h"

LINKTO_MODULE( HealthZone );

class HealthZone : public VolumeBrush
{
};

#endif // __HEALTH_ZONE_H__
