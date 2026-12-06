#include "Stdafx.h"
#include "LightCycleArena.h"
#include "LightCycleClientMgr.h"
#include "LightCycleShared.h"
#include "PlayerMgr.h"
#include "GameClientShell.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

namespace
{
	const float	kCell			= 128.0f;
	const int	kGridSize		= 1024;		// cells on each side, with the start in the middle
	const int	kMaxFree		= 160000;
	const int	kBuildRays		= 6000;		// rays for each frame of the build
	const float	kWallLow		= 24.0f;	// the wall rays over the floor
	const float	kWallHigh		= 64.0f;
	const float	kFloorBand		= 64.0f;	// a floor this far from the start floor is the arena floor
	const float	kDecisionGap	= 0.05f;
	const float	kRoadTime		= 0.8f;		// the road of a move that a rider must not reach first
	const float	kSafeMargin		= 0.25f;	// seconds before a rider that the cycle must pass a cell of its road
	// A speed zone can make the cycle faster just after a turn. A turn thus needs more free road than the straight move.
	const float	kOnRoadTime		= 0.15f;
	const float	kTurnRoadTime	= 0.3f;
	// A second turn to the same side this near the last one makes a lane narrower than the cells of the grid.
	const float	kUTurnGap		= 3.0f * 128.0f;
	// A move is a trap if its free space is less than this part of the best move, or less than kTrapTime of ride.
	const int	kTrapPart		= 3;
	const float	kTrapTime		= 4.0f;
	// A second turn to the same side this soon after the last one needs more gain: a spiral into the own trail.
	const float	kSpiralTime		= 2.5f;
	const float	kPowerupReach	= 2.5f;		// seconds: the fight rides to a powerup that it reaches first in this time
	const int	kPowerupCost	= 10;		// the way to a powerup can lose this part of the free space in own cells
	const float	kNever			= 1.0e9f;
	const float	kLongSense		= 20000.0f;

	std::vector<CLightCycleArena::Goal> s_aGoals;

	LTVector HeadingDir(int h)
	{
		return LTVector((float)(h == 0) - (float)(h == 2), 0.0f, (float)(h == 1) - (float)(h == 3));
	}

	int HeadingOf(const LTVector& v)
	{
		if (fabsf(v.x) >= fabsf(v.z)) return v.x >= 0.0f ? 0 : 2;
		return v.z >= 0.0f ? 1 : 3;
	}

	bool WorldFilter(HOBJECT hObj, void* /*pUserData*/)
	{
		if (!hObj) return false;
		if (IsMainWorld(hObj)) return true;
		uint32 nType = 0;
		g_pCommonLT->GetObjectType(hObj, &nType);
		return nType == OT_WORLDMODEL;
	}

	bool RayHits(const LTVector& vFrom, const LTVector& vTo, LTVector* pHit = LTNULL)
	{
		ClientIntersectQuery query;
		ClientIntersectInfo info;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_FilterFn = WorldFilter;
		if (!g_pLTClient->IntersectSegment(&query, &info)) return false;
		if (pHit) *pHit = info.m_Point;
		return true;
	}
}

static FILE* TraceFile()
{
	static FILE* s_pFile = LTNULL;
	static bool s_bOpened = false;
	if (!s_bOpened)
	{
		s_bOpened = true;
		const char* sz = getenv("LT_LC_TRACE");
		if (sz && *sz) s_pFile = fopen(sz, "a");
	}
	return s_pFile;
}

void LightCycleTrace(const char* szFormat, ...)
{
	FILE* pFile = TraceFile();
	if (!pFile) return;
	va_list args;
	va_start(args, szFormat);
	fprintf(pFile, "{\"t\":%.3f,", g_pLTClient->GetTime());
	vfprintf(pFile, szFormat, args);
	fprintf(pFile, "}\n");
	va_end(args);
	fflush(pFile);
}

void CLightCycleArena::SetGoals(const std::vector<Goal>& aGoals)
{
	s_aGoals = aGoals;
}

CLightCycleArena::CLightCycleArena()
{
	m_bStarted = false;
	Reset();
}

void CLightCycleArena::Reset()
{
	if (m_bStarted) LightCycleTrace("\"k\":\"reset\"");
	m_nX = m_nZ = 0;
	m_fOX = m_fOZ = m_fFloor = 0.0f;
	m_aCell.clear();
	m_aEdge.clear();
	m_aQueue.clear();
	m_nQueueNext = 0;
	m_nFree = 0;
	m_bStarted = false;
	m_bReady = false;
	m_fBuildStart = 0.0f;
	m_aBlocked.clear();
	m_mapRiders.clear();
	m_bRidersSeen = false;
	m_bRidersDown = false;
	m_sMode.clear();
	m_sGoal.clear();
	m_aGoalCells.clear();
	m_sOffGrid.clear();
	m_fLastDecision = -1.0f;
	m_fLastReport = -1.0f;
	m_nLastChoice = 0;
	m_nLastTurn = 0;
	m_fLastTurnTime = -100.0f;
	m_nLastPowerup = kLCPowerup_None;
	m_sTrap.clear();
	m_vLastTurn.Init();
	m_nPowerupCell = -1;
}

bool CLightCycleArena::IsInOpen(int nCell, int nRadius) const
{
	const int x = nCell % m_nX, z = nCell / m_nX;
	for (int dz = -nRadius; dz <= nRadius; ++dz)
	{
		for (int dx = -nRadius; dx <= nRadius; ++dx)
		{
			if (x + dx < 0 || x + dx >= m_nX || z + dz < 0 || z + dz >= m_nZ) return false;
			const int nNear = nCell + dz * m_nX + dx;
			if (m_aCell[nNear] != 1 || m_aBlocked[nNear]) return false;
		}
	}
	return true;
}

int CLightCycleArena::CellAt(float x, float z) const
{
	int i = (int)floorf((x - m_fOX) / kCell), k = (int)floorf((z - m_fOZ) / kCell);
	if (i < 0 || k < 0 || i >= m_nX || k >= m_nZ) return -1;
	return k * m_nX + i;
}

int CLightCycleArena::Neighbor(int nCell, int nHeading) const
{
	if (nCell < 0) return -1;
	int i = nCell % m_nX, k = nCell / m_nX;
	i += (nHeading == 0) - (nHeading == 2);
	k += (nHeading == 1) - (nHeading == 3);
	if (i < 0 || k < 0 || i >= m_nX || k >= m_nZ) return -1;
	return k * m_nX + i;
}

bool CLightCycleArena::IsOpen(int nCell, int nHeading) const
{
	return nCell >= 0 && (m_aEdge[nCell] & (16 << nHeading)) != 0;
}

bool CLightCycleArena::TestEdge(int nCell, int nHeading)
{
	int nNext = Neighbor(nCell, nHeading);
	int nBack = (nHeading + 2) & 3;
	m_aEdge[nCell] |= (unsigned char)(1 << nHeading);
	if (nNext < 0) return false;
	m_aEdge[nNext] |= (unsigned char)(1 << nBack);
	LTVector a(m_fOX + ((float)(nCell % m_nX) + 0.5f) * kCell, m_fFloor, m_fOZ + ((float)(nCell / m_nX) + 0.5f) * kCell);
	LTVector b = a + HeadingDir(nHeading) * kCell;
	if (m_aCell[nNext] == 0)
	{
		LTVector vHit;
		bool bFloor = RayHits(b + LTVector(0.0f, kFloorBand, 0.0f), b - LTVector(0.0f, kFloorBand, 0.0f), &vHit) && fabsf(vHit.y - m_fFloor) < kFloorBand;
		m_aCell[nNext] = bFloor ? 1 : 2;
	}
	if (m_aCell[nNext] != 1) return false;
	if (RayHits(a + LTVector(0.0f, kWallLow, 0.0f), b + LTVector(0.0f, kWallLow, 0.0f))
		|| RayHits(a + LTVector(0.0f, kWallHigh, 0.0f), b + LTVector(0.0f, kWallHigh, 0.0f))) return false;
	m_aEdge[nCell] |= (unsigned char)(16 << nHeading);
	m_aEdge[nNext] |= (unsigned char)(16 << nBack);
	return true;
}

void CLightCycleArena::BuildStep(int nRayBudget)
{
	int nRays = 0;
	while (m_nQueueNext < m_aQueue.size() && nRays < nRayBudget)
	{
		int nCell = m_aQueue[m_nQueueNext++];
		for (int h = 0; h < 4; ++h)
		{
			if (m_aEdge[nCell] & (1 << h)) continue;
			int nNext = Neighbor(nCell, h);
			bool bNew = nNext >= 0 && m_aCell[nNext] == 0;
			nRays += 3;
			if (TestEdge(nCell, h) && bNew && m_nFree < kMaxFree)
			{
				m_aQueue.push_back(nNext);
				++m_nFree;
			}
		}
	}
	if (m_nQueueNext >= m_aQueue.size())
	{
		// Keep only the box of the free cells: the flood fills of each decision walk the whole grid.
		int i0 = m_nX, i1 = -1, k0 = m_nZ, k1 = -1;
		for (int c = 0; c < m_nX * m_nZ; ++c)
		{
			if (m_aCell[c] != 1) continue;
			i0 = LTMIN(i0, c % m_nX); i1 = LTMAX(i1, c % m_nX);
			k0 = LTMIN(k0, c / m_nX); k1 = LTMAX(k1, c / m_nX);
		}
		int nX = i1 - i0 + 1, nZ = k1 - k0 + 1;
		std::vector<unsigned char> aCell((size_t)(nX * nZ)), aEdge((size_t)(nX * nZ));
		for (int k = 0; k < nZ; ++k)
		{
			for (int i = 0; i < nX; ++i)
			{
				aCell[k * nX + i] = m_aCell[(k + k0) * m_nX + i + i0];
				aEdge[k * nX + i] = m_aEdge[(k + k0) * m_nX + i + i0];
			}
		}
		m_aCell.swap(aCell);
		m_aEdge.swap(aEdge);
		m_fOX += (float)i0 * kCell;
		m_fOZ += (float)k0 * kCell;
		m_nX = nX;
		m_nZ = nZ;
		m_aQueue.clear();
		m_bReady = true;
		g_pLTClient->CPrint("LTCYCLE arena: grid of %d free cells of %d units in a box of %d x %d cells from (%.0f %.0f), in %.1f s%s", m_nFree, (int)kCell,
			m_nX, m_nZ, m_fOX, m_fOZ, g_pLTClient->GetTime() - m_fBuildStart, m_nFree >= kMaxFree ? "; the cell limit stops it" : "");
	}
}

void CLightCycleArena::MarkWalls(const std::vector< std::vector<LTVector> >& aWalls)
{
	m_aBlocked.assign(m_aCell.size(), 0);
	for (size_t w = 0; w < aWalls.size(); ++w)
	{
		const std::vector<LTVector>& aPoints = aWalls[w];
		for (size_t k = 0; k + 1 < aPoints.size(); ++k)
		{
			LTVector a = aPoints[k], d = aPoints[k + 1] - aPoints[k];
			d.y = 0.0f;
			float fLen = d.Mag();
			int nSteps = (int)(fLen / (kCell * 0.25f)) + 1;
			for (int s = 0; s <= nSteps; ++s)
			{
				LTVector p = a + d * ((float)s / (float)nSteps);
				int nCell = CellAt(p.x, p.z);
				if (nCell >= 0) m_aBlocked[nCell] = 1;
			}
		}
	}
}

void CLightCycleArena::Flood(int nStart, int nBack, float fStart, float fSpeed, std::vector<float>& aTime) const
{
	aTime.assign(m_aCell.size(), kNever);
	if (nStart < 0) return;
	float fStep = kCell / LTMAX(fSpeed, 100.0f);
	std::vector<int> aQueue;
	aQueue.reserve(4096);
	aTime[nStart] = fStart;
	aQueue.push_back(nStart);
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		int nCell = aQueue[q];
		float t = aTime[nCell] + fStep;
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(nCell, h)) continue;
			int nNext = Neighbor(nCell, h);
			if (nNext < 0 || nNext == nBack || m_aBlocked[nNext] || aTime[nNext] <= t) continue;
			aTime[nNext] = t;
			aQueue.push_back(nNext);
		}
	}
}

void CLightCycleArena::GoalCells(const Goal& goal, std::vector<int>& aCells) const
{
	aCells.clear();
	for (int nTry = 0; nTry < 2 && aCells.empty(); ++nTry)
	{
		float fNear = nTry == 0 ? -kCell * 0.25f : kCell * 2.0f;
		for (float x = goal.x0 - fNear + kCell * 0.5f; x < goal.x1 + fNear; x += kCell * 0.5f)
		{
			for (float z = goal.z0 - fNear + kCell * 0.5f; z < goal.z1 + fNear; z += kCell * 0.5f)
			{
				int nCell = CellAt(x, z);
				if (nCell >= 0 && m_aCell[nCell] == 1 && std::find(aCells.begin(), aCells.end(), nCell) == aCells.end()) aCells.push_back(nCell);
			}
		}
	}
}

void CLightCycleArena::GoalField(std::vector<int>& aDist) const
{
	aDist.assign(m_aCell.size(), -1);
	std::vector<int> aQueue;
	for (size_t i = 0; i < m_aGoalCells.size(); ++i)
	{
		aDist[m_aGoalCells[i]] = 0;
		aQueue.push_back(m_aGoalCells[i]);
	}
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		int nCell = aQueue[q];
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(nCell, h)) continue;
			int nNext = Neighbor(nCell, h);
			if (nNext < 0 || aDist[nNext] >= 0 || m_aBlocked[nNext]) continue;
			aDist[nNext] = aDist[nCell] + 1;
			aQueue.push_back(nNext);
		}
	}
}

// The own cells less the cells of the riders, less a cost for a turn: a turn must gain more than a little over the
// straight move, and a second turn to the same side soon must gain more again (a spiral into the own trail).
int CLightCycleArena::TurnScore(int nScore, int nMove, float fNow) const
{
	if (nMove == 0) return nScore;
	int nCost = 8 + abs(nScore) / 30;
	if ((nMove == 1 ? -1 : 1) == m_nLastTurn && fNow - m_fLastTurnTime < kSpiralTime) nCost *= 2;
	return nScore - nCost;
}

void CLightCycleArena::UsePowerup(CLightCycleClientMgr& cycleMgr, const PowerupCase& pc)
{
	uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup == kLCPowerup_None) return;
	float fSpeed = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	const char* szWhy = LTNULL;
	if (nPowerup == kLCPowerup_Shield)
	{
		if (pc.fMargin < kSafeMargin) szWhy = "a rider can cut the road";
		else if (pc.fFront < fSpeed * kOnRoadTime) szWhy = "a wall is near ahead and no move is free";
		else if (pc.bBoxed) szWhy = "boxed in: each move is a trap";
	}
	else if (nPowerup == kLCPowerup_Turbo)
	{
		if (pc.bGoal && pc.fFront > fSpeed * 1.5f) szWhy = "a long free road to the goal";
		else if (!pc.bGoal && pc.fMargin >= 0.0f && pc.fMargin < 0.6f && pc.fFront > fSpeed * 1.2f) szWhy = "win the race to a cell of the road against a rider";
		else if (!pc.bAnySafe && pc.fFront > fSpeed * 1.2f) szWhy = "escape: a rider can reach every road first";
	}
	else if (pc.bRiderAhead)
	{
		szWhy = "a rider is ahead";
	}
	if (!szWhy) return;
	g_pLTClient->CPrint("LTCYCLE arena: use powerup %s: %s", nPowerup < kLCPowerup_Count ? g_aszLCPowerupNames[nPowerup] : "?", szWhy);
	cycleMgr.ActivatePowerup();
}

bool CLightCycleArena::Update(CLightCycleClientMgr& cycleMgr, bool bTurnOk, int& nTurn, std::string& sWhy)
{
	nTurn = 0;
	float fNow = g_pLTClient->GetTime();
	LTVector vPos = cycleMgr.GetLocalFloorPoint();
	if (!m_bStarted)
	{
		m_bStarted = true;
		m_fBuildStart = fNow;
		m_nX = m_nZ = kGridSize;
		m_fFloor = vPos.y;
		m_fOX = floorf(vPos.x / kCell) * kCell - kCell * (float)(kGridSize / 2);
		m_fOZ = floorf(vPos.z / kCell) * kCell - kCell * (float)(kGridSize / 2);
		m_aCell.assign((size_t)(m_nX * m_nZ), 0);
		m_aEdge.assign(m_aCell.size(), 0);
		int nStart = CellAt(vPos.x, vPos.z);
		m_aCell[nStart] = 1;
		m_aQueue.push_back(nStart);
		m_nFree = 1;
	}
	if (!m_bReady)
	{
		BuildStep(kBuildRays);
		return false;
	}

	std::vector<CLightCycleClientMgr::ArenaCycle> aCycles;
	std::vector< std::vector<LTVector> > aWalls;
	cycleMgr.GetArenaInfo(aCycles, aWalls);

	// Track the riders.
	int nRiders = 0;
	for (size_t i = 0; i < aCycles.size(); ++i)
	{
		if (aCycles[i].bLocal) continue;
		++nRiders;
		Rider& r = m_mapRiders[aCycles[i].nId];
		if (!r.bSeen)
		{
			r.bSeen = true;
			r.fSpeed = 0.0f;
			r.vLast = aCycles[i].vHead;
			r.fLastTime = fNow;
		}
		float dt = fNow - r.fLastTime;
		if (dt >= 0.05f)
		{
			LTVector d = aCycles[i].vHead - r.vLast;
			d.y = 0.0f;
			float fSpeed = d.Mag() / dt;
			if (fSpeed < 10000.0f) r.fSpeed = r.fSpeed > 0.0f ? 0.6f * r.fSpeed + 0.4f * fSpeed : fSpeed;
			r.vLast = aCycles[i].vHead;
			r.fLastTime = fNow;
		}
		r.nHeading = HeadingOf(aCycles[i].vDir);
	}
	if (nRiders > 0) m_bRidersSeen = true;
	// A level can bring new riders later: the state follows the riders that ride now.
	bool bDown = m_bRidersSeen && nRiders == 0;
	if (bDown != m_bRidersDown)
	{
		m_bRidersDown = bDown;
		g_pLTClient->CPrint(bDown ? "LTCYCLE arena: the last rider is down: ride to the race end" : "LTCYCLE arena: a new rider rides");
	}

	// The goal: an unlocked race end on the grid, or any of them after the riders. A trigger can stand at the side
	// of the track: without a free cell in its box, the free cells near the box count.
	const Goal* pGoal = LTNULL;
	float fGoalDist = kNever;
	std::vector<int> aCells;
	for (size_t g = 0; g < s_aGoals.size(); ++g)
	{
		const Goal& goal = s_aGoals[g];
		if (goal.bLocked && !m_bRidersDown) continue;
		bool bInside = vPos.x >= goal.x0 && vPos.x <= goal.x1 && vPos.z >= goal.z0 && vPos.z <= goal.z1;
		if (bInside) continue;
		GoalCells(goal, aCells);
		if (aCells.empty())
		{
			if (m_sOffGrid.find("[" + goal.sName + "]") == std::string::npos)
			{
				m_sOffGrid += "[" + goal.sName + "]";
				g_pLTClient->CPrint("LTCYCLE arena: the race end %s is off the grid", goal.sName.c_str());
			}
			continue;
		}
		float cx = (goal.x0 + goal.x1) * 0.5f, cz = (goal.z0 + goal.z1) * 0.5f;
		float d = (cx - vPos.x) * (cx - vPos.x) + (cz - vPos.z) * (cz - vPos.z);
		if (d < fGoalDist)
		{
			fGoalDist = d;
			pGoal = &goal;
		}
	}
	if (pGoal && pGoal->sName != m_sGoal)
	{
		m_sGoal = pGoal->sName;
		GoalCells(*pGoal, m_aGoalCells);
		g_pLTClient->CPrint("LTCYCLE arena: goal %s (%s), %u cells", m_sGoal.c_str(), pGoal->bLocked ? "locked, the riders are down" : "unlocked", (unsigned)m_aGoalCells.size());
	}
	if (!pGoal) m_sGoal.clear();

	const uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup != m_nLastPowerup)
	{
		if (nPowerup != kLCPowerup_None)
			g_pLTClient->CPrint("LTCYCLE arena: picked up powerup %s", nPowerup < kLCPowerup_Count ? g_aszLCPowerupNames[nPowerup] : "?");
		m_nLastPowerup = nPowerup;
	}
	if (m_fLastDecision >= 0.0f && fNow - m_fLastDecision < kDecisionGap) return true;
	m_fLastDecision = fNow;
	MarkWalls(aWalls);

	float fSpeed = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	int nHeading = HeadingOf(LTVector(sinf(g_pPlayerMgr->GetPlayerYaw()), 0.0f, cosf(g_pPlayerMgr->GetPlayerYaw())));
	int nCur = CellAt(vPos.x, vPos.z);

	// The time when the first rider can be at each cell.
	m_aRiderTime.assign(m_aCell.size(), kNever);
	std::vector<float> aOne;
	bool bRiderAhead = false;
	for (size_t i = 0; i < aCycles.size(); ++i)
	{
		if (aCycles[i].bLocal) continue;
		const Rider& r = m_mapRiders[aCycles[i].nId];
		int nCell = CellAt(aCycles[i].vHead.x, aCycles[i].vHead.z);
		Flood(nCell, Neighbor(nCell, (r.nHeading + 2) & 3), 0.0f, LTMAX(r.fSpeed, 1000.0f), aOne);
		for (size_t c = 0; c < aOne.size(); ++c) if (aOne[c] < m_aRiderTime[c]) m_aRiderTime[c] = aOne[c];
		LTVector vRel = aCycles[i].vHead - vPos;
		float fAhead = vRel.Dot(HeadingDir(nHeading)), fSide = vRel.Dot(HeadingDir((nHeading + 1) & 3));
		if (fAhead > 0.0f && fAhead < 3000.0f && fabsf(fSide) < 300.0f) bRiderAhead = true;
	}

	std::vector<int> aGoalDist;
	if (!m_aGoalCells.empty()) GoalField(aGoalDist);

	// The moves: 0 on, 1 left, 2 right.
	struct Move { int nHeading; int nNext; float fFront; float fMargin; int nMine; int nTheirs; int nSpace; int nGoal; bool bValid; bool bStrict; };
	Move aMoves[3];
	const float fNeedOn = LTMAX(fSpeed * kOnRoadTime, 150.0f), fNeedTurn = LTMAX(fSpeed * kTurnRoadTime, 400.0f);
	LTVector vFromTurn = vPos - m_vLastTurn;
	vFromTurn.y = 0.0f;
	const bool bNearTurn = m_nLastTurn != 0 && vFromTurn.Mag() < kUTurnGap;
	bool bStrict = false;
	for (int m = 0; m < 3; ++m)
	{
		Move& mv = aMoves[m];
		mv.nHeading = m == 0 ? nHeading : (m == 1 ? (nHeading + 1) & 3 : (nHeading + 3) & 3);
		mv.fFront = cycleMgr.SenseLocal(HeadingDir(mv.nHeading), kLongSense);
		mv.nNext = IsOpen(nCur, mv.nHeading) ? Neighbor(nCur, mv.nHeading) : -1;
		mv.bValid = mv.fFront >= fNeedOn && mv.nNext >= 0 && !m_aBlocked[mv.nNext];
		const bool bUTurn = bNearTurn && m != 0 && (m == 1 ? -1 : 1) == m_nLastTurn;
		mv.bStrict = mv.bValid && (m == 0 || (mv.fFront >= fNeedTurn && !bUTurn));
		bStrict = bStrict || mv.bStrict;
	}
	for (int m = 0; m < 3; ++m)
	{
		Move& mv = aMoves[m];
		if (bStrict) mv.bValid = mv.bStrict;
		mv.fMargin = kNever;
		mv.nMine = mv.nTheirs = mv.nSpace = 0;
		mv.nGoal = -1;
		if (!mv.bValid) continue;
		LTVector vNext(m_fOX + ((float)(mv.nNext % m_nX) + 0.5f) * kCell, vPos.y, m_fOZ + ((float)(mv.nNext / m_nX) + 0.5f) * kCell);
		LTVector vTo = vNext - vPos;
		vTo.y = 0.0f;
		std::vector<float>& aOwn = m_aOwnTime[m];
		Flood(mv.nNext, nCur, vTo.Mag() / fSpeed, fSpeed, aOwn);
		// The road: the straight cells of the move for kRoadTime.
		int nRoad = mv.nNext;
		for (int s = 0; s < (int)(fSpeed * kRoadTime / kCell) + 1 && nRoad >= 0 && aOwn[nRoad] < kNever; ++s)
		{
			mv.fMargin = LTMIN(mv.fMargin, m_aRiderTime[nRoad] - aOwn[nRoad]);
			nRoad = IsOpen(nRoad, mv.nHeading) ? Neighbor(nRoad, mv.nHeading) : -1;
			if (nRoad >= 0 && m_aBlocked[nRoad]) break;
		}
		for (size_t c = 0; c < aOwn.size(); ++c)
		{
			bool bOwn = aOwn[c] < kNever, bRider = m_aRiderTime[c] < kNever;
			if (bOwn) ++mv.nSpace;
			if (bOwn && aOwn[c] + kSafeMargin < m_aRiderTime[c]) ++mv.nMine;
			else if (bRider && m_aRiderTime[c] < aOwn[c]) ++mv.nTheirs;
		}
		if (!aGoalDist.empty()) mv.nGoal = aGoalDist[mv.nNext];
	}

	// Choose: a valid move; then one without a rider on its road; then the goal or the most own cells.
	int nBest = -1;
	bool bAnySafe = false, bAnyEven = false;
	for (int m = 0; m < 3; ++m)
	{
		if (!aMoves[m].bValid) continue;
		if (aMoves[m].fMargin >= kSafeMargin) bAnySafe = true;
	}
	// Traps: a move into a small part of the free space. It stays valid only if each move is a trap.
	int nMaxSpace = 0;
	for (int m = 0; m < 3; ++m)
		if (aMoves[m].bValid && (!bAnySafe || aMoves[m].fMargin >= kSafeMargin)) nMaxSpace = LTMAX(nMaxSpace, aMoves[m].nSpace);
	const int nTrapCells = (int)(fSpeed * kTrapTime / kCell);
	bool aTrap[3] = { false, false, false };
	bool bAnyOpen = false;
	for (int m = 0; m < 3; ++m)
	{
		const Move& mv = aMoves[m];
		if (!mv.bValid || (bAnySafe && mv.fMargin < kSafeMargin)) continue;
		aTrap[m] = mv.nSpace * kTrapPart < nMaxSpace || mv.nSpace < nTrapCells;
		bAnyOpen = bAnyOpen || !aTrap[m];
	}
	std::string sTrap;
	static const char* const s_aMoveNames[] = { "on", "left", "right" };
	for (int m = 0; m < 3; ++m)
	{
		if (!aTrap[m] || !bAnyOpen) continue;
		aMoves[m].bValid = false;
		char sz[96];
		snprintf(sz, sizeof(sz), "%s%s %d cells", sTrap.empty() ? "" : ", ", s_aMoveNames[m], aMoves[m].nSpace);
		sTrap += sz;
	}
	if (sTrap != m_sTrap)
	{
		if (!sTrap.empty()) g_pLTClient->CPrint("LTCYCLE arena: avoid a trap: %s, the best move has %d cells", sTrap.c_str(), nMaxSpace);
		m_sTrap = sTrap;
	}
	const bool bBoxed = !bAnyOpen;
	for (int m = 0; m < 3; ++m)
	{
		if (aMoves[m].bValid && (!bAnySafe || aMoves[m].fMargin >= kSafeMargin) && aMoves[m].nMine >= aMoves[m].nTheirs) bAnyEven = true;
	}
	bool bGoalMode = false;
	for (int m = 0; m < 3; ++m) if (aMoves[m].bValid && aMoves[m].nGoal >= 0 && (!bAnySafe || aMoves[m].fMargin >= kSafeMargin)) bGoalMode = true;
	const char* szWhy = "";
	for (int m = 0; m < 3; ++m)
	{
		const Move& mv = aMoves[m];
		if (!mv.bValid) continue;
		if (bAnySafe && mv.fMargin < kSafeMargin) continue;
		if (nBest < 0) { nBest = m; continue; }
		const Move& best = aMoves[nBest];
		if (!bAnySafe)
		{
			if (mv.fMargin > best.fMargin + 0.05f) nBest = m;
			continue;
		}
		if (bGoalMode)
		{
			if (mv.nGoal >= 0 && (best.nGoal < 0 || mv.nGoal < best.nGoal)) nBest = m;
			continue;
		}
		if (bAnyEven && mv.nMine < mv.nTheirs) continue;
		if (bAnyEven && best.nMine < best.nTheirs) { nBest = m; continue; }
		if (TurnScore(aMoves[m].nMine - aMoves[m].nTheirs, m, fNow) > TurnScore(best.nMine - best.nTheirs, nBest, fNow)) nBest = m;
	}
	if (nBest < 0)
	{
		// No valid move: the most free road.
		nBest = 0;
		for (int m = 1; m < 3; ++m) if (aMoves[m].fFront > aMoves[nBest].fFront) nBest = m;
		szWhy = "no free move: the most free road";
	}
	else if (!bAnySafe) szWhy = "a rider can reach every road first: the latest one";
	else if (bGoalMode) szWhy = "the shortest free way to the goal";
	else szWhy = "the most own cells";

	int nPowerupMove = -1, nPowerupCell = -1;
	if (bAnySafe && !bGoalMode && nBest >= 0 && aMoves[nBest].bValid && cycleMgr.GetLocalPowerup() == kLCPowerup_None)
	{
		std::vector<CLightCycleClientMgr::ArenaPowerup> aPowerups;
		cycleMgr.GetShownPowerups(aPowerups);
		const Move& best = aMoves[nBest];
		float fFirst = kPowerupReach;
		for (size_t p = 0; p < aPowerups.size(); ++p)
		{
			int nCell = CellAt(aPowerups[p].vPos.x, aPowerups[p].vPos.z);
			if (nCell < 0 || !IsInOpen(nCell, 2)) continue;
			for (int m = 0; m < 3; ++m)
			{
				const Move& mv = aMoves[m];
				if (!mv.bValid || mv.fMargin < kSafeMargin) continue;
				if (mv.nMine - mv.nTheirs < best.nMine - best.nTheirs - best.nSpace / kPowerupCost) continue;
				float fTime = m_aOwnTime[m][nCell];
				if (fTime < fFirst && fTime + kSafeMargin < m_aRiderTime[nCell])
				{
					fFirst = fTime;
					nPowerupMove = m;
					nPowerupCell = nCell;
				}
			}
		}
		if (nPowerupMove >= 0)
		{
			if (nPowerupMove != nBest) szWhy = "the way to a powerup";
			nBest = nPowerupMove;
		}
	}
	if (nPowerupCell != m_nPowerupCell)
	{
		if (nPowerupCell >= 0)
			g_pLTClient->CPrint("LTCYCLE arena: ride to a powerup at (%.0f %.0f)", m_fOX + ((float)(nPowerupCell % m_nX) + 0.5f) * kCell, m_fOZ + ((float)(nPowerupCell / m_nX) + 0.5f) * kCell);
		m_nPowerupCell = nPowerupCell;
	}

	std::string sMode = m_bRidersDown ? "riders down" : (bGoalMode ? "goal" : "fight");
	if (sMode != m_sMode)
	{
		g_pLTClient->CPrint("LTCYCLE arena: mode %s%s%s", sMode.c_str(), m_sGoal.empty() ? "" : ", goal ", m_sGoal.c_str());
		m_sMode = sMode;
	}
	const Move& chosen = aMoves[nBest];
	if (fNow - m_fLastReport >= 2.0f)
	{
		m_fLastReport = fNow;
		std::string sRiders;
		for (std::map<int, Rider>::const_iterator it = m_mapRiders.begin(); it != m_mapRiders.end(); ++it)
		{
			bool bRides = false;
			for (size_t i = 0; i < aCycles.size(); ++i) bRides = bRides || (!aCycles[i].bLocal && aCycles[i].nId == it->first);
			if (!bRides) continue;
			char sz[64];
			snprintf(sz, sizeof(sz), " %d:%.0f/h%d", it->first, it->second.fSpeed, it->second.nHeading);
			sRiders += sz;
		}
		g_pLTClient->CPrint("LTCYCLE arena: %s at (%.0f %.0f) speed %.0f; on %d/%d/%d, left %d/%d/%d, right %d/%d/%d (own/rider/space), margin %.2f; riders%s",
			sMode.c_str(), vPos.x, vPos.z, fSpeed, aMoves[0].nMine, aMoves[0].nTheirs, aMoves[0].nSpace, aMoves[1].nMine, aMoves[1].nTheirs, aMoves[1].nSpace,
			aMoves[2].nMine, aMoves[2].nTheirs, aMoves[2].nSpace, chosen.fMargin >= kNever ? 99.0f : chosen.fMargin, sRiders.empty() ? " none" : sRiders.c_str());
	}

	if (TraceFile())
	{
		std::string sRid;
		for (size_t i = 0; i < aCycles.size(); ++i)
		{
			if (aCycles[i].bLocal) continue;
			const Rider& r = m_mapRiders[aCycles[i].nId];
			char sz[128];
			snprintf(sz, sizeof(sz), "%s[%d,%.0f,%.0f,%d,%.0f]", sRid.empty() ? "" : ",", aCycles[i].nId, aCycles[i].vHead.x, aCycles[i].vHead.z, r.nHeading, r.fSpeed);
			sRid += sz;
		}
		std::string sMv;
		for (int m = 0; m < 3; ++m)
		{
			const Move& mv = aMoves[m];
			char sz[160];
			snprintf(sz, sizeof(sz), "%s[%d,%d,%.0f,%.2f,%d,%d,%d,%d]", m ? "," : "", (int)mv.bValid, (int)mv.bStrict, LTMIN(mv.fFront, 99999.0f), LTMIN(mv.fMargin, 99.0f), mv.nMine, mv.nTheirs, mv.nSpace, (int)aTrap[m]);
			sMv += sz;
		}
		LightCycleTrace("\"k\":\"d\",\"ft\":%.4f,\"x\":%.0f,\"z\":%.0f,\"h\":%d,\"v\":%.0f,\"c\":%d,\"best\":%d,\"ok\":%d,\"why\":\"%s\",\"mv\":[%s],\"r\":[%s]",
			g_pGameClientShell->GetFrameTime(), vPos.x, vPos.z, nHeading, fSpeed, nCur, nBest, (int)bTurnOk, szWhy, sMv.c_str(), sRid.c_str());
	}
	PowerupCase pc = { chosen.fMargin, chosen.fFront, bRiderAhead, bGoalMode, bBoxed || !chosen.bValid, bAnySafe };
	UsePowerup(cycleMgr, pc);

	if (nBest != 0 && (bTurnOk || !aMoves[0].bValid))
	{
		nTurn = nBest == 2 ? 1 : -1;
		sWhy = szWhy;
		if (!bStrict) sWhy += " (a tight turn: no other move)";
		m_nLastTurn = nTurn;
		m_fLastTurnTime = fNow;
		m_vLastTurn = vPos;
	}
	m_nLastChoice = nBest;
	return true;
}
