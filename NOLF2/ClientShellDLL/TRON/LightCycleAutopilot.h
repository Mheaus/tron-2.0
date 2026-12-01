#ifndef __LIGHT_CYCLE_AUTOPILOT_H__
#define __LIGHT_CYCLE_AUTOPILOT_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

class CLightCycleClientMgr;

// Test tool: LT_LC_AUTOPILOT=1 steers the local cycle with sensors like the AI sensors, so a race can
// run to its end without a person at the keys. The cycle can crash. It is off by default.
// LT_LC_ROUTE=<file> makes it follow a route computed offline from the map: one leg per line,
// "name|x z x z ..." (turn points), "name|loop x z ..." (corners of a hold loop) or "name|exit x z ..." (a leg that
// leaves the loop at its first point). The legs follow each other; the console variable LTAutopilotLeg starts an
// exit leg.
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

		struct RouteLeg
		{
			std::string			sName;
			bool				bLoop;
			bool				bExit;
			std::vector<LTVector>	aPoints;
		};

		void	Turn(CLightCycleClientMgr& cycleMgr, bool bRight, const char* szReason);
		bool	GetGoal(const LTVector& vPos, LTVector& vGoal);
		bool	LoadRoute();
		void	StartLeg(int nLeg);
		void	UpdateRoute(CLightCycleClientMgr& cycleMgr);

		std::vector<RouteLeg>	m_aLegs;
		int		m_nLeg;			// the leg that the cycle rides, -1 without a route
		size_t	m_nNext;		// the next point of the leg
		int		m_nExitLeg;		// an exit leg that waits for its corner of the loop, else -1
		int		m_nRides;
		float	m_fMaxSideError;
		std::string	m_sLegCmd;		// the last value of LTAutopilotLeg that the autopilot used
		int		m_nDodge;			// 1 or -1: the cycle left the route to the right or the left
		LTVector	m_vDodgeDir;		// the direction of the route before the dodge
		LTVector	m_vDodgeStart;

		float	m_fLastTurnTime;
		float	m_fNextWanderTime;
};

#endif
