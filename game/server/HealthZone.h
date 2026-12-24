// HealthZone: a volume of the retail Disc Arena worlds (ClassDef 0x102c6a3c of the gamep5 OBJECT.LTO, parent VolumeBrush).
// Retail replaces the container physics (0x10020e00): the Damage property changes the hit points of each
// character inside, Damage points per second (a negative Damage heals). See HealthZone.cpp.

#ifndef __HEALTH_ZONE_H__
#define __HEALTH_ZONE_H__

#include "VolumeBrush.h"

LINKTO_MODULE( HealthZone );

class HealthZone : public VolumeBrush
{
	protected :

		virtual void UpdatePhysics(ContainerPhysics* pCPStruct);
};

#endif // __HEALTH_ZONE_H__
