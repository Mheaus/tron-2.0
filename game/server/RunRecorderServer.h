#ifndef __RUN_RECORDER_SERVER_H__
#define __RUN_RECORDER_SERVER_H__

#include "ltbasetypes.h"

class ILTBaseClass;

// The server half of the run recorder (game/shared/RunRecorder.h): the objects of the world, the AI volumes, the damage,
// the deaths and the level messages. It reads the objects and never changes them. Each hook returns at once if the
// recorder is off.
namespace RunRecorderServer
{
	void	Update(float fElapsed);
	// The objects of the world before are about to go: the recorder forgets their handles.
	void	OnPreStartWorld();
	void	NoteDamage(HOBJECT hVictim, HOBJECT hDamager, int eType, float fRaw, float fFinal, float fAbsorb, float fHitPoints, float fArmor);
	void	NoteDeath(HOBJECT hCharacter);
	void	NoteLevelMsg(ILTBaseClass* pSender, ILTBaseClass* pOwner, const char* szTargets, const char* szMsg);
	void	NoteProjectile(HOBJECT hProjectile);
	void	NoteImpact(HOBJECT hProjectile, HOBJECT hObj);
}

#endif
