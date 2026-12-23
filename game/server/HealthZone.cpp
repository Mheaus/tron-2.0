#include "StdAfx.h"
#include "HealthZone.h"

LINKFROM_MODULE( HealthZone );

BEGIN_CLASS(HealthZone)
END_CLASS_DEFAULT_FLAGS_PLUGIN(HealthZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL, CVolumePlugin)

CMDMGR_BEGIN_REGISTER_CLASS( HealthZone )
CMDMGR_END_REGISTER_CLASS( HealthZone, VolumeBrush )
