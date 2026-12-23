// HealthZone: a volume of the retail Disc Arena worlds (ClassDef 0x102c6a3c of the gamep5 OBJECT.LTO, parent VolumeBrush).
// Its container physics (0x10020e00) is the VolumeBrush physics (0x100e2600) without the damage part,
// so its Damage property has no effect.
#ifndef __HEALTH_ZONE_H__
#define __HEALTH_ZONE_H__

#include "VolumeBrush.h"

LINKTO_MODULE( HealthZone );

class HealthZone : public VolumeBrush
{
	protected :

		virtual bool DamagesContents() const { return false; }
};

#endif // __HEALTH_ZONE_H__
