#ifndef __LIGHT_CYCLE_AUTOPILOT_H__
#define __LIGHT_CYCLE_AUTOPILOT_H__

#include "ltbasetypes.h"

class CLightCycleClientMgr;

// Test tool: LT_LC_AUTOPILOT=1 steers the local cycle with sensors like the AI sensors, so a race can
// run to its end without a person at the keys. The cycle can crash. It is off by default.
class CLightCycleAutopilot
{
	public :

		CLightCycleAutopilot();

		static bool	IsEnabled();

		// The race of the local cycle starts again: forget the last turn.
		void	Reset();

		// Called once each frame while the local cycle rides.
		void	Update(CLightCycleClientMgr& cycleMgr);

	private :

		void	Turn(CLightCycleClientMgr& cycleMgr, bool bRight, const char* szReason);
		bool	GetGoal(const LTVector& vPos, LTVector& vGoal);

		float	m_fLastTurnTime;
		float	m_fNextWanderTime;
};

#endif
