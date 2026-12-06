#ifndef __LIGHT_CYCLE_ARENA_H__
#define __LIGHT_CYCLE_ARENA_H__

#include "ltbasetypes.h"
#include <map>
#include <string>
#include <vector>

class CLightCycleClientMgr;

// LT_LC_TRACE=<file>: one JSON line per call (the time first), for the analysis of the fight mode.
void LightCycleTrace(const char* szFormat, ...);

// The fight mode of the light cycle autopilot (a test tool, "ride fight" of the test bot). It needs no route:
// - At the start of a ride it builds a grid of the arena (cells of kArenaCell) with rays from the start point: the floor
//   of each cell and the walls between cells. The build runs over some frames.
// - Each update it puts the trails on the grid and tracks each rider: head, heading, speed.
// - For each move (on, left, right) a flood fill with time gives the cells that the local cycle reaches before
//   every rider (a Voronoi split of the free space). A move is unsafe if a rider can reach a cell of its road
//   before the local cycle plus a margin. The best safe move has the most own cells less the cells of the riders,
//   and a move with fewer own cells than the riders is taken only without another one.
// - A race end (a player trigger of the test bot list, on the grid) that is unlocked, or any of them after the last rider
//   crashed, makes it ride the shortest free way there.
// - Without a powerup and with a safe move, it rides to a shown powerup in the open that it reaches first in a few seconds.
// - A trap: a move whose free space is less than a third of the best move, or less than 4 s of ride. It is taken
//   only without another move. A second turn to the same side within 2.5 s needs more gain (no spiral into the trail).
// - Turbo: to win a race to a cell against a rider, on a long free road to the goal, or to escape when a rider can
//   reach every road first. Shield: when a rider can cut the road, or when each move is a trap. The other
//   powerups: when a rider is ahead. The log gives each pickup and each use.
class CLightCycleArena
{
	public :

		struct Goal
		{
			std::string	sName;
			float		x0, z0, x1, z1;
			bool		bLocked;
		};

		// The test bot gives the player triggers near the cycle.
		static void	SetGoals(const std::vector<Goal>& aGoals);

		CLightCycleArena();

		void	Reset();

		// One frame of the ride. Returns -1 (turn left), 0 or 1 (turn right). bTurnOk: the time since the last turn
		// allows a turn that is not forced. Returns false while the grid is not ready: the caller steers.
		bool	Update(CLightCycleClientMgr& cycleMgr, bool bTurnOk, int& nTurn, std::string& sWhy);

	private :

		struct Rider
		{
			LTVector	vLast;
			float		fLastTime;
			float		fSpeed;
			int			nHeading;
			bool		bSeen;
		};

		int		CellAt(float x, float z) const;
		// All cells within nRadius cells are free floor without a trail.
		bool	IsInOpen(int nCell, int nRadius) const;
		bool	IsOpen(int nCell, int nHeading) const;
		int		Neighbor(int nCell, int nHeading) const;
		void	BuildStep(int nRayBudget);
		bool	TestEdge(int nCell, int nHeading);
		void	MarkWalls(const std::vector< std::vector<LTVector> >& aWalls);
		// Time flood fill from nStart (reached at fStart), with no step back to nBack. aTime gets seconds per cell.
		void	Flood(int nStart, int nBack, float fStart, float fSpeed, std::vector<float>& aTime) const;
		void	GoalCells(const Goal& goal, std::vector<int>& aCells) const;
		void	GoalField(std::vector<int>& aDist) const;
		struct PowerupCase
		{
			float	fMargin;
			float	fFront;
			bool	bRiderAhead;
			bool	bGoal;
			bool	bBoxed;		// each move is a trap, or no move is free
			bool	bAnySafe;
		};
		void	UsePowerup(CLightCycleClientMgr& cycleMgr, const PowerupCase& pc);
		int		TurnScore(int nScore, int nMove, float fNow) const;

		// The grid
		int		m_nX, m_nZ;
		float	m_fOX, m_fOZ, m_fFloor;
		std::vector<unsigned char>	m_aCell;	// 0 unknown, 1 free, 2 no floor
		std::vector<unsigned char>	m_aEdge;	// bit h: the way to the neighbor at heading h is tested; bit 4 + h: it is open
		std::vector<int>	m_aQueue;
		size_t	m_nQueueNext;
		int		m_nFree;
		bool	m_bStarted;
		bool	m_bReady;
		float	m_fBuildStart;

		// The live state
		std::vector<unsigned char>	m_aBlocked;
		std::map<int, Rider>	m_mapRiders;
		bool	m_bRidersSeen;
		bool	m_bRidersDown;
		std::string	m_sMode;
		std::string	m_sGoal;
		std::vector<int>	m_aGoalCells;
		std::string	m_sOffGrid;		// the race ends that the log shows off the grid
		float	m_fLastDecision;
		float	m_fLastReport;
		int		m_nLastChoice;
		int		m_nLastTurn;	// -1 left, 1 right, 0 none
		float	m_fLastTurnTime;
		unsigned char	m_nLastPowerup;
		std::string	m_sTrap;		// the trap that the log shows now
		LTVector	m_vLastTurn;
		int		m_nPowerupCell;
		std::vector<float>	m_aRiderTime;
		std::vector<float>	m_aOwnTime[3];
};

#endif
