#include "Stdafx.h"
#include "LightCycleArena.h"
#include "LightCycleClientMgr.h"
#include "LightCycleShared.h"
#include "PlayerMgr.h"
#include "GameClientShell.h"
#include <algorithm>
#include <chrono>
#include <string.h>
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
	// A turbo held this long with no kill or escape for it: use it on a long free road. A held turbo blocks the slot.
	const float	kTurboHold		= 8.0f;
	// The part of hits that keeps the full kill value (the attacks of the fight sandboxes hit 39 %), the prior of the
	// part (1 hit in 2 attacks), the least kill value, and the time after the predicted kill that still counts as a hit.
	const float	kAttackPart		= 0.35f;
	const int	kAttackPriorHits	= 1;
	const int	kAttackPriorRuns	= 2;
	const float	kKillScaleMin	= 0.2f;
	const float	kAttackGrace	= 1.0f;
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
	// Turns to the same side in a row, each this soon after the one before, make a run. A third turn of a run costs
	// more: the cycle turns in a circle and closes itself in.
	const float	kRunGap			= 10.0f;
	const int	kRunTurns		= 2;
	const int	kPocketCells	= 1500;
	const float	kSealTime		= 2.0f;
	const float	kPowerupReach	= 2.5f;		// seconds: the fight rides to a powerup that it reaches first in this time
	const int	kPowerupCost	= 10;		// the way to a powerup can lose this part of the free space in own cells
	const float	kNever			= 1.0e9f;
	const float	kLongSense		= 20000.0f;
	// Longer than the rides of the sandbox measures (lc-fight-*: 60 s), which thus measure the look-ahead alone.
	const float	kHuntAfter		= 65.0f;
	const float	kPowerupScoreLoss	= 150.0f;	// the way to a powerup can lose this much of the look-ahead score
	const float	kDeathScore		= -100000.0f;	// the look-ahead score of a plan that crashes, plus 1000 a second before the crash
	// The value of a powerup that a plan takes (the local cycle holds none): a shield is one more trail hit and a ram,
	// a turbo or a missile a kill, a trail reset an escape. A turbo curse speeds the local cycle too, a force use makes
	// the riders use their shields: no value. Retail pickup: the boxes overlap, 97 + 4 units across (player).
	const float	kPowerupValue[kLCPowerup_Count] = { 500.0f, 300.0f, 100.0f, 250.0f, 100.0f, 0.0f, 250.0f, 200.0f, 0.0f, 250.0f };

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
	m_nAttacks = m_nAttackHits = 0;
	m_nAttackRider = -1;
	m_fAttackEnd = 0.0f;
	m_fKillScale = 1.0f;
	Reset();
}

void CLightCycleArena::Reset()
{
	if (m_bStarted) LightCycleTrace("\"k\":\"reset\"");
	// The rider ids change with each ride: an open attack ends here as a miss.
	if (m_nAttackRider >= 0)
	{
		m_nAttackRider = -1;
		m_fKillScale = LTCLAMP((float)(m_nAttackHits + kAttackPriorHits) / (float)(m_nAttacks + kAttackPriorRuns) / kAttackPart, kKillScaleMin, 1.0f);
		g_pLTClient->CPrint("LTCYCLE arena: attack missed (the ride ended): %d hits of %d attacks, the kill value is %.0f %%", m_nAttackHits, m_nAttacks, m_fKillScale * 100.0f);
	}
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
	m_fLastFrame = -1.0f;
	m_nOwnWall = -1;
	m_fLastReport = -1.0f;
	m_nLastChoice = 0;
	m_nLastTurn = 0;
	m_fLastTurnTime = -100.0f;
	m_nLastPowerup = kLCPowerup_None;
	m_fPickTime = 0.0f;
	m_sTrap.clear();
	m_vLastTurn.Init();
	m_aTurns.clear();
	m_nRunDir = 0;
	m_nRunLen = 0;
	m_aGrown.clear();
	m_aGrownStamp.clear();
	m_aPocketSeen.clear();
	m_aPocketQueue.clear();
	m_nPocketStamp = 0;
	m_nPlanPocket = -1;
	m_bPlanSealable = false;
	m_nPowerupCell = -1;
	m_aSegments.clear();
	m_aEdgeDist.clear();
	m_commit.bOn = false;
	m_commit.fTurnTime = 0.0f;
	m_commit.nSecondMove = 0;
	m_commit.nRider = -1;
	m_fNormalMax = 0.0f;
	m_fAddUp = 400.0f;
	m_fAddDown = 100.0f;
	m_fNearDist = 75.0f;
	m_fTurboMax = 0.0f;
	m_fTurboAccel = 0.0f;
	m_bHoldTurbo = false;
	m_aSimPowerups.clear();
	m_nPlanPowerup = -1;
	m_aSegStart.clear();
	m_aSegList.clear();
	m_aStamp.clear();
	m_aSeen.clear();
	m_nStamp = 0;
	m_bHunt = false;
	m_fCalmStart = -1.0f;
	m_nLastRiders = 0;
	m_fMaxSpeed = 0.0f;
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
		BuildEdgeDist();
		g_pLTClient->CPrint("LTCYCLE arena: grid of %d free cells of %d units in a box of %d x %d cells from (%.0f %.0f), in %.1f s%s", m_nFree, (int)kCell,
			m_nX, m_nZ, m_fOX, m_fOZ, g_pLTClient->GetTime() - m_fBuildStart, m_nFree >= kMaxFree ? "; the cell limit stops it" : "");
		if (TraceFile())
		{
			// The free cells, as runs of each row: [row, first column, last column].
			std::string sRuns;
			for (int k = 0; k < m_nZ; ++k)
			{
				for (int i = 0; i < m_nX; ++i)
				{
					if (m_aCell[k * m_nX + i] != 1) continue;
					int j = i;
					while (j + 1 < m_nX && m_aCell[k * m_nX + j + 1] == 1) ++j;
					char sz[48];
					snprintf(sz, sizeof(sz), "%s[%d,%d,%d]", sRuns.empty() ? "" : ",", k, i, j);
					sRuns += sz;
					i = j;
				}
			}
			LightCycleTrace("\"k\":\"grid\",\"ox\":%.0f,\"oz\":%.0f,\"cell\":%.0f,\"nx\":%d,\"nz\":%d,\"runs\":[%s]", m_fOX, m_fOZ, kCell, m_nX, m_nZ, sRuns.c_str());
		}
	}
}

void CLightCycleArena::BuildEdgeDist()
{
	// A free cell with a closed side touches a world wall: 1. Then one more for each open step.
	m_aEdgeDist.assign(m_aCell.size(), 255);
	std::vector<int> aQueue;
	for (int c = 0; c < m_nX * m_nZ; ++c)
	{
		if (m_aCell[c] != 1) continue;
		bool bEdge = false;
		for (int h = 0; h < 4; ++h) bEdge = bEdge || !IsOpen(c, h);
		if (!bEdge) continue;
		m_aEdgeDist[c] = 1;
		aQueue.push_back(c);
	}
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		const int c = aQueue[q];
		if (m_aEdgeDist[c] >= 8) continue;
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(c, h)) continue;
			const int n = Neighbor(c, h);
			if (n < 0 || m_aEdgeDist[n] <= m_aEdgeDist[c] + 1) continue;
			m_aEdgeDist[n] = (unsigned char)(m_aEdgeDist[c] + 1);
			aQueue.push_back(n);
		}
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
	if (SameSideRun(nMove == 1 ? -1 : 1, fNow) >= kRunTurns) nCost *= 3;
	return nScore - nCost;
}

void CLightCycleArena::RecordTurn(int nTurn, const LTVector& vPos, float fNow)
{
	m_nLastTurn = nTurn;
	m_fLastTurnTime = fNow;
	m_vLastTurn = vPos;
	const TurnMark mark = { fNow, nTurn };
	m_aTurns.push_back(mark);
	if (m_aTurns.size() > 16) m_aTurns.erase(m_aTurns.begin());
}

int CLightCycleArena::SameSideRun(int nDir, float fNow) const
{
	int n = 0;
	float fAfter = fNow;
	for (size_t i = m_aTurns.size(); i-- > 0;)
	{
		if (m_aTurns[i].nDir != nDir || fAfter - m_aTurns[i].fTime > kRunGap) break;
		++n;
		fAfter = m_aTurns[i].fTime;
	}
	return n;
}

void CLightCycleArena::PrepareStamps()
{
	if (m_aStamp.size() == m_aCell.size()) return;
	m_aStamp.assign(m_aCell.size(), 0);
	m_aSeen.assign(m_aCell.size(), -1);
	m_aGrownStamp.assign(m_aCell.size(), 0);
	m_aPocketSeen.assign(m_aCell.size(), 0);
}

void CLightCycleArena::GrowObstacles()
{
	m_aGrown.assign(m_aCell.size(), 0);
	for (int k = 0; k < m_nZ; ++k)
	{
		for (int i = 0; i < m_nX; ++i)
		{
			const int c = k * m_nX + i;
			const bool bEdge = i == 0 || k == 0 || i == m_nX - 1 || k == m_nZ - 1;
			if (!bEdge && m_aCell[c] == 1 && !m_aBlocked[c]) continue;
			for (int dk = -1; dk <= 1; ++dk)
			{
				for (int di = -1; di <= 1; ++di)
				{
					if (i + di < 0 || k + dk < 0 || i + di >= m_nX || k + dk >= m_nZ) continue;
					m_aGrown[c + dk * m_nX + di] = 1;
				}
			}
		}
	}
}

int CLightCycleArena::PocketCells(int nStart, float fArrive, int nRegion, bool& bSealable)
{
	bSealable = false;
	if (nStart < 0 || m_aGrown.size() != m_aCell.size()) return -1;
	int aExempt[4];
	for (int h = 0; h < 4; ++h) aExempt[h] = Neighbor(nStart, h);
	++m_nPocketStamp;
	m_aPocketQueue.clear();
	m_aPocketQueue.push_back(nStart);
	m_aPocketSeen[nStart] = m_nPocketStamp;
	float fRider = kNever;
	for (size_t q = 0; q < m_aPocketQueue.size(); ++q)
	{
		const int c = m_aPocketQueue[q];
		fRider = LTMIN(fRider, m_aRiderTime[c]);
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(c, h)) continue;
			const int n = Neighbor(c, h);
			if (n < 0 || m_aCell[n] != 1 || m_aBlocked[n] || m_aStamp[n] == m_nStamp || m_aPocketSeen[n] == m_nPocketStamp) continue;
			m_aPocketSeen[n] = m_nPocketStamp;
			const bool bExempt = n == aExempt[0] || n == aExempt[1] || n == aExempt[2] || n == aExempt[3];
			if (!bExempt && (m_aGrown[n] || m_aGrownStamp[n] == m_nStamp))
			{
				// A cell at the border of the pocket. The mouth is one of them: a rider that reaches one reaches the pocket.
				fRider = LTMIN(fRider, m_aRiderTime[n]);
				continue;
			}
			m_aPocketQueue.push_back(n);
			if ((int)m_aPocketQueue.size() > kPocketCells) return -1;
		}
	}
	const int nCells = (int)m_aPocketQueue.size();
	if (2 * nCells >= nRegion) return -1;
	bSealable = fRider < fArrive + kSealTime;
	return nCells;
}

bool CLightCycleArena::IsFreeSlot(uint8 nPowerup)
{
	return nPowerup == kLCPowerup_None || nPowerup == kLCPowerup_TurboCurse || nPowerup == kLCPowerup_ForceUse;
}

void CLightCycleArena::UsePowerup(CLightCycleClientMgr& cycleMgr, const PowerupCase& pc)
{
	uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup == kLCPowerup_None) return;
	float fSpeed = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	const char* szWhy = LTNULL;
	switch (nPowerup)
	{
		case kLCPowerup_Shield:
			// The shield stays on until a trail hit, and a body touch crashes the rider: use it at once, as the riders do.
			szWhy = "a shield stays on until a trail hit: one more life, and a rider that touches the cycle crashes";
			break;
		case kLCPowerup_Turbo:
			if (pc.bTurbo) szWhy = pc.szTurboWhy;
			else if (!pc.bSearch && pc.bGoal && pc.fFront > fSpeed * 1.5f) szWhy = "a long free road to the goal";
			else if (!pc.bSearch && !pc.bAnySafe && pc.fFront > fSpeed * 1.2f) szWhy = "escape: a rider can reach every road first";
			else if (pc.fHeld > kTurboHold && !pc.bAllCrash && pc.fFront > fSpeed * 1.5f) szWhy = "no better time came: speed on a long free road, and the slot is free again";
			break;
		case kLCPowerup_TrailReset:
			if (pc.bSearch ? pc.bAllCrash : pc.bBoxed) szWhy = "escape: each plan crashes, the reset removes all trails";
			break;
		case kLCPowerup_Missile:
			if (pc.bMissileLine) szWhy = "a rider will be on the line of the missile";
			break;
		case kLCPowerup_TrailSpike:
			if (pc.bRiderBeside) szWhy = "a rider rides beside the cycle";
			break;
		case kLCPowerup_WallExtender:
			szWhy = "a longer trail is more wall for the kills";
			break;
		case kLCPowerup_Grab:
			szWhy = "it takes the powerup of a rider or of the grid";
			break;
		default:
			// TurboCurse speeds the local cycle too; ForceUse makes the riders use their shields: held, a pickup replaces it.
			break;
	}
	if (!szWhy) return;
	const char* szName = nPowerup < kLCPowerup_Count ? g_aszLCPowerupNames[nPowerup] : "?";
	g_pLTClient->CPrint("LTCYCLE arena: use powerup %s: %s", szName, szWhy);
	LightCycleTrace("\"k\":\"pu\",\"ev\":\"use\",\"type\":\"%s\",\"why\":\"%s\"", szName, szWhy);
	cycleMgr.ActivatePowerup();
}

bool CLightCycleArena::WorldFree(int nCell, int nHeading, float fDist) const
{
	for (float f = 0.0f; f < fDist; f += kCell)
	{
		if (nCell < 0 || m_aCell[nCell] != 1 || !IsOpen(nCell, nHeading)) return false;
		nCell = Neighbor(nCell, nHeading);
	}
	return true;
}

bool CLightCycleArena::Update(CLightCycleClientMgr& cycleMgr, bool bTurnOk, int& nTurn, std::string& sWhy)
{
	nTurn = 0;
	float fNow = g_pLTClient->GetTime();
	const float fFrame = m_fLastFrame >= 0.0f && fNow > m_fLastFrame ? LTMIN(fNow - m_fLastFrame, 0.1f) : 0.0f;
	m_fLastFrame = fNow;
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
	if (m_nAttackRider >= 0)
	{
		bool bAlive = false;
		for (size_t i = 0; i < aCycles.size(); ++i) bAlive = bAlive || (!aCycles[i].bLocal && aCycles[i].nId == m_nAttackRider);
		if (!bAlive || fNow > m_fAttackEnd)
		{
			if (!bAlive) ++m_nAttackHits;
			m_nAttackRider = -1;
			const float fPart = (float)(m_nAttackHits + kAttackPriorHits) / (float)(m_nAttacks + kAttackPriorRuns);
			m_fKillScale = LTCLAMP(fPart / kAttackPart, kKillScaleMin, 1.0f);
			g_pLTClient->CPrint("LTCYCLE arena: attack %s: %d hits of %d attacks, the kill value is %.0f %%", bAlive ? "missed" : "hit",
				m_nAttackHits, m_nAttacks, m_fKillScale * 100.0f);
		}
	}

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
	if (m_fCalmStart < 0.0f || nRiders < m_nLastRiders) m_fCalmStart = fNow;
	m_nLastRiders = nRiders;
	const bool bHunt = nRiders > 0 && fNow - m_fCalmStart > kHuntAfter;
	if (bHunt != m_bHunt)
	{
		m_bHunt = bHunt;
		if (bHunt) g_pLTClient->CPrint("LTCYCLE arena: hunt: no rider crashed for %.0f s, the most own cells choose the move", kHuntAfter);
		else g_pLTClient->CPrint("LTCYCLE arena: the hunt ends");
	}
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
		{
			const char* szName = nPowerup < kLCPowerup_Count ? g_aszLCPowerupNames[nPowerup] : "?";
			const char* szHow = m_nPlanPowerup >= 0 ? "the look-ahead took it for its value" : (m_nPowerupCell >= 0 ? "the way to a powerup" : "on the road");
			g_pLTClient->CPrint("LTCYCLE arena: picked up powerup %s (%s)", szName, szHow);
			LightCycleTrace("\"k\":\"pu\",\"ev\":\"pick\",\"type\":\"%s\",\"why\":\"%s\"", szName, szHow);
		}
		m_nLastPowerup = nPowerup;
		m_fPickTime = fNow;
	}
	if (m_fLastDecision >= 0.0f && fNow - m_fLastDecision < kDecisionGap)
	{
		// The second turn of an attack plan comes at its time, between two decisions: a cut-off needs the exact point.
		// The turn comes at the frame nearest its time: a frame can be longer than one look-ahead step.
		if (m_commit.bOn && fNow + 0.5f * fFrame >= m_commit.fTurnTime && bTurnOk)
		{
			const int nHeadingNow = HeadingOf(LTVector(sinf(g_pPlayerMgr->GetPlayerYaw()), 0.0f, cosf(g_pPlayerMgr->GetPlayerYaw())));
			const int nNew = m_commit.nSecondMove == 1 ? (nHeadingNow + 1) & 3 : (nHeadingNow + 3) & 3;
			const float fSpeedNow = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
			m_commit.bOn = false;
			if (cycleMgr.SenseLocal(HeadingDir(nNew), kLongSense) >= LTMAX(fSpeedNow * kTurnRoadTime, 400.0f))
			{
				nTurn = m_commit.nSecondMove == 2 ? 1 : -1;
				sWhy = "look-ahead: the turn of the attack plan at its time";
				RecordTurn(nTurn, vPos, fNow);
			}
			else g_pLTClient->CPrint("LTCYCLE arena: attack rider %d: the road of the second turn is not free, the plan stops", m_commit.nRider);
		}
		return true;
	}
	m_fLastDecision = fNow;
	const std::chrono::steady_clock::time_point tDecision = std::chrono::steady_clock::now();
	MarkWalls(aWalls);
	GrowObstacles();
	PrepareStamps();
	m_nRunDir = m_aTurns.empty() ? 0 : m_aTurns.back().nDir;
	m_nRunLen = m_nRunDir != 0 ? SameSideRun(m_nRunDir, fNow) : 0;

	float fSpeed = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	m_fMaxSpeed = LTMAX(m_fMaxSpeed, fSpeed);
	const LIGHTCYCLE_SPEEDS& speeds = cycleMgr.GetLocalSpeedValues();
	m_fNormalMax = LTMIN(m_fMaxSpeed, speeds.fBaseSpeed + speeds.fMaxManualSpeedAdd);
	if (m_fNormalMax < 100.0f) m_fNormalMax = m_fMaxSpeed;
	if (speeds.fMaxWallAccelRate > 0.0f) m_fAddUp = speeds.fMaxWallAccelRate;
	if (speeds.fNormalDecelRate > 0.0f) m_fAddDown = speeds.fNormalDecelRate;
	if (speeds.fMaxWallDist > 0.0f) m_fNearDist = speeds.fMaxWallDist;
	int nHeading = HeadingOf(LTVector(sinf(g_pPlayerMgr->GetPlayerYaw()), 0.0f, cosf(g_pPlayerMgr->GetPlayerYaw())));
	int nCur = CellAt(vPos.x, vPos.z);

	// The time when the first rider can be at each cell.
	m_aRiderTime.assign(m_aCell.size(), kNever);
	std::vector<float> aOne;
	bool bRiderAhead = false, bMissileLine = false, bRiderBeside = false;
	float fMissileRider = kNever;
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
		// A missile at MissileSpeed along the heading: the rider must be on its line when it gets there. The body of a
		// rider is 16 units wide across its heading and 76.6 along it.
		const LTVector vRiderDir = HeadingDir(r.nHeading);
		const bool bParallel = (r.nHeading & 1) == (nHeading & 1);
		const float fMissile = LTMAX(CLightCycleButeMgr::Instance()->GetGlobals().fMissileSpeed, 1000.0f);
		const float fSideThen = fSide + vRiderDir.Dot(HeadingDir((nHeading + 1) & 3)) * r.fSpeed * fAhead / fMissile;
		if (fAhead > 150.0f && fAhead < 8000.0f && fabsf(fSideThen) < (bParallel ? 12.0f : 60.0f))
		{
			bMissileLine = true;
			fMissileRider = LTMIN(fMissileRider, fAhead);
		}
		if (bParallel && fabsf(fAhead) < 300.0f && fabsf(fSide) > 48.0f && fabsf(fSide) < 400.0f) bRiderBeside = true;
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

	// Hunt: a move into a pocket that a rider can seal counts only the cells of the pocket (it then becomes a trap).
	if (m_bHunt && m_aGoalCells.empty())
	{
		++m_nStamp;
		for (int m = 0; m < 3; ++m)
		{
			Move& mv = aMoves[m];
			if (!mv.bValid) continue;
			bool bSealable;
			const int nPocket = PocketCells(mv.nNext, m_aOwnTime[m][mv.nNext], mv.nSpace, bSealable);
			if (nPocket < 0 || !bSealable) continue;
			mv.nMine = LTMIN(mv.nMine, nPocket);
			mv.nSpace = LTMIN(mv.nSpace, nPocket);
		}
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

	SearchResult search;
	search.bDone = false;
	bool bSearchForce = false;
	if (!bGoalMode && !m_bHunt)
	{
		BuildSegments(aWalls);
		m_nOwnWall = -1;
		for (size_t i = 0; i < aCycles.size(); ++i) if (aCycles[i].bLocal) m_nOwnWall = aCycles[i].nWall;
		std::vector<SimCycle> aStart;
		SimCycle bot;
		bot.nId = -1;
		bot.x = vPos.x;
		bot.z = vPos.z;
		bot.nHeading = nHeading;
		bot.fSpeed = fSpeed;
		bot.fMaxSpeed = m_fNormalMax;
		bot.fAddMax = speeds.fMaxExternalSpeedAdd;
		bot.fAdd = LTMIN(LTMAX(fSpeed - m_fNormalMax, 0.0f), bot.fAddMax);
		bot.bNear = cycleMgr.IsLocalNearTrail();
		bot.nLastSide = m_nLastTurn;
		bot.fKillTime = -1.0f;
		bot.fCornerX = vPos.x;
		bot.fCornerZ = vPos.z;
		bot.bDead = false;
		bot.bShield = cycleMgr.IsLocalShield();
		bot.fAccel = -1.0f;
		m_fTurboMax = speeds.fMaxTurboSpeed;
		m_fTurboAccel = speeds.fTurboAccelRate;
		m_bHoldTurbo = cycleMgr.GetLocalPowerup() == kLCPowerup_Turbo && m_fTurboMax > m_fNormalMax;
		if (cycleMgr.IsLocalTurbo() && m_fTurboMax > m_fNormalMax)
		{
			bot.fMaxSpeed = m_fTurboMax;
			bot.fAccel = m_fTurboAccel;
		}
		// The powerups that a plan can take: in reach of the look-ahead, worth more than the held one.
		m_aSimPowerups.clear();
		{
			const uint8 nHeld = cycleMgr.GetLocalPowerup();
			const float fHeld = IsFreeSlot(nHeld) ? 0.0f : kPowerupValue[nHeld < kLCPowerup_Count ? nHeld : kLCPowerup_Random];
			std::vector<CLightCycleClientMgr::ArenaPowerup> aShown;
			cycleMgr.GetShownPowerups(aShown);
			for (size_t p = 0; p < aShown.size() && m_aSimPowerups.size() < 16; ++p)
			{
				const LTVector d = aShown[p].vPos - vPos;
				const uint8 nType = aShown[p].nType < kLCPowerup_Count ? aShown[p].nType : (uint8)kLCPowerup_Random;
				const float fValue = kPowerupValue[nType] - fHeld;
				if (fValue <= 0.0f || fabsf(d.x) + fabsf(d.z) > fSpeed * 2.5f) continue;
				const SimPowerup pu = { aShown[p].vPos.x, aShown[p].vPos.z, nType, fValue };
				m_aSimPowerups.push_back(pu);
			}
		}
		Segment seg = { vPos.x, vPos.z, vPos.x, vPos.z };
		bot.aPath.push_back(seg);
		aStart.push_back(bot);
		for (size_t i = 0; i < aCycles.size(); ++i)
		{
			if (aCycles[i].bLocal) continue;
			const Rider& r = m_mapRiders[aCycles[i].nId];
			SimCycle c;
			c.nId = aCycles[i].nId;
			c.x = aCycles[i].vHead.x;
			c.z = aCycles[i].vHead.z;
			c.nHeading = r.nHeading;
			c.fSpeed = c.fMaxSpeed = LTMAX(r.fSpeed, 800.0f);
			// The last corner and the side of the last turn come from the trail: [.., corner before, last corner, head].
			c.fCornerX = c.x - 1000.0f;
			c.fCornerZ = c.z;
			c.nLastSide = 0;
			if (aCycles[i].nWall >= 0 && aCycles[i].nWall < (int)aWalls.size())
			{
				const std::vector<LTVector>& aTrail = aWalls[aCycles[i].nWall];
				const size_t n = aTrail.size();
				if (n >= 2)
				{
					c.fCornerX = aTrail[n - 2].x;
					c.fCornerZ = aTrail[n - 2].z;
				}
				if (n >= 3)
				{
					const int h0 = HeadingOf(aTrail[n - 2] - aTrail[n - 3]), h1 = HeadingOf(aTrail[n - 1] - aTrail[n - 2]);
					c.nLastSide = h1 == ((h0 + 1) & 3) ? -1 : (h1 == ((h0 + 3) & 3) ? 1 : 0);
				}
			}
			// A rider near a trail now holds a part of the trail add; it loses it at NormalDecelRate after it leaves the trail.
			c.fAddMax = speeds.fMaxExternalSpeedAdd;
			c.bNear = false;
			c.fAccel = 0.0f;
			c.fAdd = 0.0f;
			c.fKillTime = -1.0f;
			c.bDead = false;
			c.bShield = aCycles[i].bShield;
			Segment cs = { c.x, c.z, c.x, c.z };
			c.aPath.push_back(cs);
			aStart.push_back(c);
		}
		float aFront[3];
		for (int m = 0; m < 3; ++m) aFront[m] = aMoves[m].fFront;
		Search(aStart, aFront, bTurnOk, fNow, search);
		nBest = search.nMove;
		bSearchForce = nBest != 0 && search.aDeath[0] >= 0.0f;
		szWhy = search.aScore[nBest] <= kDeathScore + 1.0e4f ? "look-ahead: each plan crashes, the latest crash" : "look-ahead";
	}

	int nPowerupMove = -1, nPowerupCell = -1;
	if (search.bDone && search.nPowerup != m_nPlanPowerup)
	{
		if (search.nPowerup >= 0)
		{
			const SimPowerup& pu = m_aSimPowerups[search.nPowerup];
			g_pLTClient->CPrint("LTCYCLE arena: the plan takes powerup %s at (%.0f %.0f)", g_aszLCPowerupNames[pu.nType], pu.x, pu.z);
		}
		m_nPlanPowerup = search.nPowerup;
	}
	if (!search.bDone) m_nPlanPowerup = -1;
	// The old way to a powerup: for powerups that the look-ahead does not reach.
	if (bAnySafe && !bGoalMode && nBest >= 0 && aMoves[nBest].bValid && IsFreeSlot(cycleMgr.GetLocalPowerup()) && !(search.bDone && search.nPowerup >= 0))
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
				if (m != 0 && SameSideRun(m == 1 ? -1 : 1, fNow) >= kRunTurns) continue;
				if (mv.nMine - mv.nTheirs < best.nMine - best.nTheirs - best.nSpace / kPowerupCost) continue;
				float fTime = m_aOwnTime[m][nCell];
				if (search.bDone && (search.aDeath[m] >= 0.0f || search.aScore[m] < search.aScore[nBest] - kPowerupScoreLoss)) continue;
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
			snprintf(sz, sizeof(sz), "%s[%d,%.0f,%.0f,%d,%.0f,%.0f]", sRid.empty() ? "" : ",", aCycles[i].nId, aCycles[i].vHead.x, aCycles[i].vHead.z, r.nHeading, r.fSpeed, aCycles[i].fTrailMax);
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
		std::string sSearch;
		if (search.bDone)
		{
			char sz[256];
			snprintf(sz, sizeof(sz), ",\"s\":{\"sc\":[%.0f,%.0f,%.0f],\"de\":[%.2f,%.2f,%.2f],\"pl\":[%d,%d,%d],\"n\":%d,\"ms\":%.2f,\"pk\":[%d,%d],\"run\":%d,\"kv\":[%d,%.2f,%.0f,%.2f,%d,%d],\"pr\":[",
				LTMAX(search.aScore[0], -1.0e6f), LTMAX(search.aScore[1], -1.0e6f), LTMAX(search.aScore[2], -1.0e6f), search.aDeath[0], search.aDeath[1], search.aDeath[2],
				search.nMove, search.nTurnStep, search.nSecondMove, search.nPlans, search.fMs, search.nPocket, (int)search.bSealable, m_nRunDir * m_nRunLen,
				search.nKillRider, search.fKillTime, search.fKillValue, search.fKillChance, search.nVariants, (int)search.bCommit);
			sSearch = sz;
			for (int i = 0; i < search.nPredict; ++i)
			{
				snprintf(sz, sizeof(sz), "%s[%.0f,%.0f,%.0f]", i ? "," : "", search.aPredict[i][0], search.aPredict[i][1], search.aPredict[i][2]);
				sSearch += sz;
			}
			sSearch += "]}";
		}
		const float fDecisionMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tDecision).count();
		float fTrailMax = 0.0f;
		for (size_t i = 0; i < aCycles.size(); ++i) if (aCycles[i].bLocal) fTrailMax = aCycles[i].fTrailMax;
		LightCycleTrace("\"k\":\"d\",\"ft\":%.4f,\"dms\":%.2f,\"nt\":%d,\"tm\":%.0f,\"x\":%.0f,\"z\":%.0f,\"h\":%d,\"v\":%.0f,\"c\":%d,\"best\":%d,\"ok\":%d,\"why\":\"%s\",\"mv\":[%s],\"r\":[%s]%s",
			g_pGameClientShell->GetFrameTime(), fDecisionMs, (int)cycleMgr.IsLocalNearTrail(), fTrailMax, vPos.x, vPos.z, nHeading, fSpeed, nCur, nBest, (int)bTurnOk, szWhy, sMv.c_str(), sRid.c_str(), sSearch.c_str());
	}
	// A missile goes through trails and cuts them. Only a world wall before the rider stops it.
	if (bMissileLine) bMissileLine = WorldFree(nCur, nHeading, fMissileRider);
	const bool bAllCrash = search.bDone && search.aScore[search.nMove] <= kDeathScore + 1.0e4f;
	PowerupCase pc = { chosen.fMargin, chosen.fFront, bRiderAhead, bGoalMode, bBoxed || !chosen.bValid, bAnySafe, search.bDone, bAllCrash,
		search.bTurbo, search.szTurboWhy, bMissileLine, bRiderBeside, fNow - m_fPickTime };
	UsePowerup(cycleMgr, pc);

	const bool bTurnNow = nBest != 0 && (bTurnOk || !aMoves[0].bValid || bSearchForce);
	// Keep a kill plan for the next decision if its first move happens now as planned.
	const bool bKillPlan = search.bDone && search.nKillRider >= 0 && nBest == search.nMove && (nBest == 0 || bTurnNow) && search.fTurnAt > fNow;
	if (bKillPlan)
	{
		if (!m_commit.bOn || m_commit.nRider != search.nKillRider)
		{
			g_pLTClient->CPrint("LTCYCLE arena: attack rider %d: a kill in %.2f s, chance %.0f %%", search.nKillRider, search.fKillTime, search.fKillChance * 100.0f);
			if (m_nAttackRider < 0)
			{
				++m_nAttacks;
				m_nAttackRider = search.nKillRider;
				m_fAttackEnd = fNow + search.fKillTime + kAttackGrace;
			}
		}
		m_commit.bOn = true;
		m_commit.fTurnTime = search.fTurnAt;
		m_commit.nSecondMove = search.nSecondMove;
		m_commit.nRider = search.nKillRider;
	}
	else m_commit.bOn = false;
	if (bTurnNow)
	{
		nTurn = nBest == 2 ? 1 : -1;
		sWhy = szWhy;
		if (!bStrict) sWhy += " (a tight turn: no other move)";
		RecordTurn(nTurn, vPos, fNow);
	}
	m_nLastChoice = nBest;
	return true;
}

namespace
{
	const float	kSimStep		= 0.02f;
	const int	kSimSteps		= 80;		// 1.6 s
	const int	kTurnSteps[]	= { 5, 10, 17, 25, 35, 47, 62 };	// the times of the second turn, in steps
	const float	kPredictTime	= 0.5f;
	// The retail rider AI (AILightCycle::Decide): its half length from the animation dims, a think each server frame,
	// the turn gate at the Normal difficulty, the side and far sensors of LightCycles.txt.
	const float	kRiderHalfLength	= 76.6f;
	const float	kRiderThinkStep		= 1.0f / 60.0f;
	const float	kRiderGate			= 0.75f * 76.6f;
	const float	kRiderSideSensor	= 160.0f;
	const float	kRiderFarSensor		= 1600.0f;
	// The body boxes of CLightCycleMgr::TestBodies (rider half length x body half width; the player is 4 long),
	// with a margin for the error of the model.
	const float	kBodyAlong		= 76.6f + 4.0f + 24.0f;
	const float	kBodyAcross		= 16.0f + 16.0f + 24.0f;
	// Measured on the local cycle: a turn keeps 84.5 % of the speed, which comes back at about 690 units/s2.
	const float	kTurnKeep		= 0.845f;
	const float	kAccel			= 690.0f;
	// The end score: the cells that the local cycle reaches before a rider. A rider claims cells only up to this time,
	// so open space far from the riders counts.
	const float	kRiderReach		= 0.8f;
	const int	kSpaceCap		= 3000;
	// A kill: kKillValue, and up to kKillEarly more for a kill at once (less for a later one). Search checks the plans
	// with a kill again with the riders kVariantSpeed faster and slower, and with the second turn kLateSteps later:
	// the value counts the part of the speed variants that kill, and the plan takes the worst crash of all variants.
	const float	kKillValue		= 800.0f;
	const float	kKillEarly		= 600.0f;
	const float	kVariantSpeed	= 0.1f;
	const int	kVariantPlans	= 3;
	const int	kLateSteps		= 2;
	// The rest of the plan of the last decision that kills: this more, so that a near tie does not drop the kill.
	const float	kCommitBonus	= 100.0f;
	// A plan that ends this near (in cells) to a world wall: a cost. The lane along an arena wall gives no speed (only
	// trails do) and riders pin the cycle there.
	const int	kEdgeCells		= 2;
	const float	kEdgeCost		= 150.0f;
	// A shield hit this near (Manhattan) to a rider head: the body of the rider is next.
	const float	kShieldBodyGap	= 400.0f;
	const float	kPickReach		= 97.0f + 4.0f - 6.0f;
	const float	kRiderPickReach	= 97.0f + 19.0f;
	// A plan that breaks a trail with the shield: the shield is one life.
	const float	kShieldSpend	= 600.0f;
	// The turbo is used for a plan that it makes this much better (a kill), or that lives when each plan without it crashes.
	const float	kTurboGain		= 300.0f;
	const int	kTurboPlans		= 4;
	const float	kRiderBodyAlong	= 76.6f * 2.0f;
	const float	kRiderBodyAcross	= 16.0f * 2.0f;
	const float	kTurnCost		= 15.0f;
	const float	kNearDist		= 300.0f;
	const float	kNearCost		= 4.0f;
	const float	kHitEps			= 0.5f;
	// A turn that makes the third (or later) turn of a run (SameSideRun) costs this for each turn of the run after the
	// second. It is more than kPocketOpenCost, and a plan with a run cost gets no kRiderKill: a predicted kill does not
	// pay for a circle. A crash (-100000) or a much smaller space still costs more.
	const float	kRunCost		= 300.0f;
	const float	kRunCostMax		= 900.0f;
	// A plan that ends in a pocket that no rider can seal soon: a cost, so that open space wins a tie.
	const float	kPocketOpenCost	= 150.0f;
	// Between plans of equal score, the plan whose first turn (now or later) goes to the other side than the last turn
	// wins. Without it, a tie goes to the first plan of the search, a left turn: the cycle circles to the left.
	const float	kOtherSideBonus	= 5.0f;

	// The segment a-b against the segment s, which is 2 units longer at each end. t: the part of a-b to the cross.
	bool CrossSegment(float ax, float az, float bx, float bz, float sx0, float sz0, float sx1, float sz1, float& t)
	{
		float sx = sx1 - sx0, sz = sz1 - sz0;
		const float fLen = sqrtf(sx * sx + sz * sz);
		if (fLen < 0.01f) return false;
		const float ux = sx / fLen * 2.0f, uz = sz / fLen * 2.0f;
		const float px = sx0 - ux, pz = sz0 - uz;
		sx += 2.0f * ux;
		sz += 2.0f * uz;
		const float rx = bx - ax, rz = bz - az;
		const float fDen = rx * sz - rz * sx;
		if (fabsf(fDen) < 1.0e-6f) return false;
		const float tt = ((px - ax) * sz - (pz - az) * sx) / fDen;
		const float uu = ((px - ax) * rz - (pz - az) * rx) / fDen;
		if (tt < 0.0f || tt > 1.0f || uu < 0.0f || uu > 1.0f) return false;
		t = tt;
		return true;
	}

	float Dot2(float ax, float az, const LTVector& d)
	{
		return ax * d.x + az * d.z;
	}
}

void CLightCycleArena::BuildSegments(const std::vector< std::vector<LTVector> >& aWalls)
{
	m_aSegments.clear();
	m_aSegWall.clear();
	for (size_t w = 0; w < aWalls.size(); ++w)
	{
		for (size_t k = 0; k + 1 < aWalls[w].size(); ++k)
		{
			const LTVector& a = aWalls[w][k];
			const LTVector& b = aWalls[w][k + 1];
			if (fabsf(a.x - b.x) + fabsf(a.z - b.z) < 0.5f) continue;
			Segment s = { a.x, a.z, b.x, b.z };
			m_aSegments.push_back(s);
			m_aSegWall.push_back((int)w);
		}
	}
	const int nCells = m_nX * m_nZ;
	m_aSegStart.assign((size_t)nCells + 1, 0);
	std::vector< std::pair<int, int> > aPairs;
	aPairs.reserve(m_aSegments.size() * 8);
	for (size_t i = 0; i < m_aSegments.size(); ++i)
	{
		const Segment& s = m_aSegments[i];
		float dx = s.x1 - s.x0, dz = s.z1 - s.z0;
		const float fLen = sqrtf(dx * dx + dz * dz);
		dx /= fLen;
		dz /= fLen;
		int nLast = -1;
		const int nSteps = (int)((fLen + 4.0f) / (kCell * 0.5f)) + 1;
		for (int k = 0; k <= nSteps; ++k)
		{
			const float f = -2.0f + (fLen + 4.0f) * (float)k / (float)nSteps;
			const int c = CellAt(s.x0 + dx * f, s.z0 + dz * f);
			if (c < 0 || c == nLast) continue;
			nLast = c;
			aPairs.push_back(std::make_pair(c, (int)i));
		}
	}
	std::sort(aPairs.begin(), aPairs.end());
	aPairs.erase(std::unique(aPairs.begin(), aPairs.end()), aPairs.end());
	m_aSegList.resize(aPairs.size());
	for (size_t i = 0; i < aPairs.size(); ++i)
	{
		m_aSegList[i] = aPairs[i].second;
		m_aSegStart[aPairs[i].first + 1]++;
	}
	for (int c = 0; c < nCells; ++c) m_aSegStart[c + 1] += m_aSegStart[c];
}

// The free distance along a heading, up to fDist: the trails, the trails of the plan, and with bEdges the walls of the
// grid. Returns -1 if nothing is hit.
float CLightCycleArena::CastAxis(float x, float z, int nHeading, float fDist, const std::vector<SimCycle>& aSim, bool bEdges, bool bSkipOwn) const
{
	const LTVector d = HeadingDir(nHeading);
	const float ex = x + d.x * fDist, ez = z + d.z * fDist;
	float fBest = -1.0f;
	int c = CellAt(x, z);
	if (c < 0) return bEdges ? 0.0f : -1.0f;
	const int ix = c % m_nX, iz = c / m_nX;
	float fEdge;
	switch (nHeading & 3)
	{
		case 0: fEdge = m_fOX + (float)(ix + 1) * kCell - x; break;
		case 2: fEdge = x - (m_fOX + (float)ix * kCell); break;
		case 1: fEdge = m_fOZ + (float)(iz + 1) * kCell - z; break;
		default: fEdge = z - (m_fOZ + (float)iz * kCell); break;
	}
	for (;;)
	{
		for (int k = m_aSegStart[c]; k < m_aSegStart[c + 1]; ++k)
		{
			if (bSkipOwn && m_nOwnWall >= 0 && m_aSegWall[m_aSegList[k]] == m_nOwnWall) continue;
			const Segment& s = m_aSegments[m_aSegList[k]];
			float t;
			if (!CrossSegment(x, z, ex, ez, s.x0, s.z0, s.x1, s.z1, t)) continue;
			const float f = t * fDist;
			if (f > kHitEps && (fBest < 0.0f || f < fBest)) fBest = f;
		}
		if (fBest >= 0.0f && fBest <= fEdge) break;
		if (fEdge >= fDist) break;
		const int n = Neighbor(c, nHeading);
		if (bEdges && (!IsOpen(c, nHeading) || n < 0 || m_aCell[n] != 1))
		{
			const float f = LTMAX(fEdge, 0.0f);
			if (fBest < 0.0f || f < fBest) fBest = f;
			break;
		}
		if (n < 0) break;
		c = n;
		fEdge += kCell;
	}
	for (size_t i = bSkipOwn ? 1 : 0; i < aSim.size(); ++i)
	{
		const std::vector<Segment>& aPath = aSim[i].aPath;
		for (size_t k = 0; k < aPath.size(); ++k)
		{
			const Segment& s = aPath[k];
			float t;
			if (!CrossSegment(x, z, ex, ez, s.x0, s.z0, s.x1, s.z1, t)) continue;
			const float f = t * fDist;
			if (f > kHitEps && (fBest < 0.0f || f < fBest)) fBest = f;
		}
	}
	return fBest;
}

float CLightCycleArena::ScoreEnd(const std::vector<SimCycle>& aSim, int& nPocket, bool& bSealable)
{
	nPocket = -1;
	bSealable = false;
	++m_nStamp;
	for (size_t i = 0; i < aSim.size(); ++i)
	{
		for (size_t k = 0; k < aSim[i].aPath.size(); ++k)
		{
			const Segment& s = aSim[i].aPath[k];
			const float dx = s.x1 - s.x0, dz = s.z1 - s.z0;
			const int nSteps = (int)((fabsf(dx) + fabsf(dz)) / 32.0f) + 1;
			for (int j = 0; j <= nSteps; ++j)
			{
				const int c = CellAt(s.x0 + dx * (float)j / (float)nSteps, s.z0 + dz * (float)j / (float)nSteps);
				if (c < 0 || m_aStamp[c] == m_nStamp) continue;
				m_aStamp[c] = m_nStamp;
				const int ci = c % m_nX, ck = c / m_nX;
				for (int dk = -1; dk <= 1; ++dk)
					for (int di = -1; di <= 1; ++di)
						if (ci + di >= 0 && ck + dk >= 0 && ci + di < m_nX && ck + dk < m_nZ) m_aGrownStamp[c + dk * m_nX + di] = m_nStamp;
			}
		}
	}
	// One flood from all cycles at once, a layer for each cell. A cell goes to the first cycle; a tie goes to the riders.
	const int nRider = m_nStamp * 2, nOwn = m_nStamp * 2 + 1;
	std::vector<int> aBot, aRid, aNext;
	const int nStart = CellAt(aSim[0].x, aSim[0].z);
	if (nStart < 0) return 0.0f;
	float fRiderSpeed = 0.0f;
	for (size_t i = 1; i < aSim.size(); ++i)
	{
		if (aSim[i].bDead) continue;
		const int c = CellAt(aSim[i].x, aSim[i].z);
		if (c < 0) continue;
		m_aSeen[c] = nRider;
		aRid.push_back(c);
		fRiderSpeed = LTMAX(fRiderSpeed, aSim[i].fSpeed);
	}
	m_aSeen[nStart] = nOwn;
	aBot.push_back(nStart);
	int nCount = 1;
	const int nRiderLayers = (int)(fRiderSpeed * kRiderReach / kCell);
	for (int nLayer = 1; !aBot.empty() && nCount < kSpaceCap; ++nLayer)
	{
		for (int nSide = 0; nSide < 2; ++nSide)
		{
			std::vector<int>& aFront = nSide == 0 ? aRid : aBot;
			if (nSide == 0 && nLayer > nRiderLayers) { aRid.clear(); continue; }
			aNext.clear();
			for (size_t q = 0; q < aFront.size(); ++q)
			{
				const int c = aFront[q];
				for (int h = 0; h < 4; ++h)
				{
					if (!IsOpen(c, h)) continue;
					const int n = Neighbor(c, h);
					if (n < 0 || m_aCell[n] != 1 || m_aBlocked[n] || m_aStamp[n] == m_nStamp) continue;
					if (m_aSeen[n] == nRider || m_aSeen[n] == nOwn) continue;
					m_aSeen[n] = nSide == 0 ? nRider : nOwn;
					aNext.push_back(n);
					if (nSide == 1) ++nCount;
				}
			}
			aFront.swap(aNext);
		}
	}
	const float fSpace = (float)LTMIN(nCount, kSpaceCap);
	nPocket = PocketCells(nStart, kSimSteps * kSimStep, nCount, bSealable);
	if (nPocket < 0) return fSpace;
	return bSealable ? LTMIN(fSpace, (float)nPocket) : fSpace - kPocketOpenCost;
}

bool CLightCycleArena::SimulatePlan(std::vector<SimCycle>& aSim, int nMove, int nTurnStep, int nSecondMove, const float aFront[3], PlanResult& plan,
	float aPredict[8][3], int& nPredict)
{
	SimCycle& bot = aSim[0];
	int nTurns = 0;
	float fNear = 0.0f;
	float fDeath = -1.0f;
	plan.fKillValue = 0.0f;
	plan.nKillRider = -1;
	plan.fKillTime = -1.0f;
	plan.nPowerup = -1;
	plan.fMinRider = 1.0e9f;
	plan.bShieldSpent = false;
	bool aTaken[16];
	const int nPowerups = LTMIN((int)m_aSimPowerups.size(), 16);
	for (int p = 0; p < nPowerups; ++p) aTaken[p] = false;
	nPredict = 0;
	m_nPlanPocket = -1;
	m_bPlanSealable = false;
	const int nPredictStep = (int)(kPredictTime / kSimStep + 0.5f);
	const float fLeg1Limit = aFront[nMove] - 8.0f;
	const float fHorizon = kSimSteps * kSimStep;
	float fLeg1 = 0.0f;
	bool bLeg1 = true;

	struct Local
	{
		static void Turn(SimCycle& c, int nHeading, float fKeep)
		{
			const int nOld = c.nHeading;
			c.nHeading = nHeading & 3;
			c.nLastSide = c.nHeading == ((nOld + 1) & 3) ? -1 : 1;
			c.fSpeed *= fKeep;
			c.fCornerX = c.x;
			c.fCornerZ = c.z;
			Segment s = { c.x, c.z, c.x, c.z };
			c.aPath.push_back(s);
		}
	};
	if (nMove != 0)
	{
		Local::Turn(bot, nMove == 1 ? bot.nHeading + 1 : bot.nHeading + 3, kTurnKeep);
		++nTurns;
	}
	for (int nStep = 0; nStep < kSimSteps && fDeath < 0.0f; ++nStep)
	{
		const float fNow = (float)(nStep + 1) * kSimStep;
		if (nStep == nTurnStep && nSecondMove != 0)
		{
			Local::Turn(bot, nSecondMove == 1 ? bot.nHeading + 1 : bot.nHeading + 3, kTurnKeep);
			++nTurns;
			bLeg1 = false;
		}
		// The riders decide on the state at the start of the step (AILightCycle::Decide, in sight of the player).
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			SimCycle& r = aSim[i];
			if (r.bDead) continue;
			const int h = r.nHeading, nLeft = (h + 1) & 3, nRight = (h + 3) & 3, nBack = (h + 2) & 3;
			const float fMove = r.fSpeed * kRiderThinkStep;
			const bool F = CastAxis(r.x, r.z, h, LTMAX(2.0f * fMove, r.fSpeed * kSimStep + 4.0f), aSim, true) >= 0.0f;
			const float fR = CastAxis(r.x, r.z, nRight, kRiderSideSensor, aSim, true);
			const float fL = CastAxis(r.x, r.z, nLeft, kRiderSideSensor, aSim, true);
			const bool R = fR >= 0.0f, L = fL >= 0.0f;
			// The trail add: trails only, not the world walls.
			r.bNear = (R && fR <= m_fNearDist && CastAxis(r.x, r.z, nRight, m_fNearDist, aSim, false) >= 0.0f)
				|| (L && fL <= m_fNearDist && CastAxis(r.x, r.z, nLeft, m_fNearDist, aSim, false) >= 0.0f);
			const float rx = bot.x - r.x, rz = bot.z - r.z;
			const bool bBotLeft = Dot2(rx, rz, HeadingDir(nLeft)) > 0.0f;
			if (L && F) { Local::Turn(r, nRight, 1.0f); continue; }
			if (R && F) { Local::Turn(r, nLeft, 1.0f); continue; }
			if (F)
			{
				int nL = 0, nR = 0;
				if (bBotLeft)
				{
					nL = bot.nHeading == nRight ? 5 : 10;
					if (bot.nHeading == nRight) nR += 5;
				}
				else nR = bot.nHeading == nRight ? 10 : 5;
				const float fRF = CastAxis(r.x, r.z, nRight, kRiderFarSensor, aSim, true);
				const float fLF = CastAxis(r.x, r.z, nLeft, kRiderFarSensor, aSim, true);
				if (fRF >= 0.0f) nL += (int)((1.0f - (fRF / kRiderFarSensor) * (fRF / kRiderFarSensor)) * 20.0f);
				if (fLF >= 0.0f) nR += (int)((1.0f - (fLF / kRiderFarSensor) * (fLF / kRiderFarSensor)) * 20.0f);
				// Retail: +10 to the side opposite the last turn if its far sensor is free.
				if (fRF < 0.0f && r.nLastSide == -1) nR += 10;
				if (fLF < 0.0f && r.nLastSide == 1) nL += 10;
				Local::Turn(r, nR > nL ? nRight : nLeft, 1.0f);
				continue;
			}
			if (fabsf(r.x - r.fCornerX) + fabsf(r.z - r.fCornerZ) < kRiderGate) continue;
			const LTVector vBotDir = HeadingDir(bot.nHeading);
			const float tx = bot.x + vBotDir.x * (kRiderHalfLength + bot.fSpeed * kRiderThinkStep) - r.x;
			const float tz = bot.z + vBotDir.z * (kRiderHalfLength + bot.fSpeed * kRiderThinkStep) - r.z;
			const int nDirT = HeadingOf(LTVector(tx, 0.0f, tz));
			const bool bAheadT = Dot2(tx, tz, HeadingDir(h)) > 0.0f;
			if (bAheadT && (nDirT == nRight || nDirT == nLeft) && (bot.nHeading == nRight || bot.nHeading == nLeft))
			{
				// The player crosses my path: if I reach the crossing first, I ride on to cut him off.
				const float fDist = sqrtf(rx * rx + rz * rz);
				const LTVector vMy = HeadingDir(h);
				float t;
				if (CrossSegment(r.x, r.z, r.x + vMy.x * fDist, r.z + vMy.z * fDist, bot.x, bot.z, bot.x + vBotDir.x * fDist, bot.z + vBotDir.z * fDist, t))
				{
					const float fMyTime = t * fDist / LTMAX(r.fSpeed, 1.0f);
					const float cx = r.x + vMy.x * t * fDist, cz = r.z + vMy.z * t * fDist;
					const float fBotTime = (fabsf(cx - bot.x) + fabsf(cz - bot.z)) / LTMAX(bot.fSpeed, 1.0f);
					if (fBotTime > fMyTime) continue;
				}
			}
			const float fSideNear = 2.0f * fMove + kRiderHalfLength;
			if (nDirT == nRight && !(R && fR < fSideNear)) Local::Turn(r, nRight, 1.0f);
			else if (nDirT == nLeft && !(L && fL < fSideNear)) Local::Turn(r, nLeft, 1.0f);
			else if (nDirT == nBack)
			{
				if (Dot2(tx, tz, HeadingDir(nLeft)) > 0.0f) { if (!L) Local::Turn(r, nLeft, 1.0f); }
				else if (!R) Local::Turn(r, nRight, 1.0f);
			}
		}
		// The trail add of the local cycle.
		{
			const float fR = CastAxis(bot.x, bot.z, (bot.nHeading + 3) & 3, m_fNearDist, aSim, false);
			const float fL = CastAxis(bot.x, bot.z, (bot.nHeading + 1) & 3, m_fNearDist, aSim, false);
			bot.bNear = fR >= 0.0f || fL >= 0.0f;
		}
		// All cycles move.
		for (size_t i = 0; i < aSim.size(); ++i)
		{
			SimCycle& c = aSim[i];
			if (c.bDead) continue;
			const float fStep = c.fSpeed * kSimStep;
			float fHit = CastAxis(c.x, c.z, c.nHeading, fStep, aSim, i != 0 || !bLeg1);
			if (i == 0 && bLeg1 && fLeg1 + fStep > fLeg1Limit)
			{
				const float f = LTMAX(fLeg1Limit - fLeg1, 0.0f);
				if (fHit < 0.0f || f < fHit) fHit = f;
			}
			if (i == 0 && c.bShield && fHit >= 0.0f)
			{
				// The shield takes one hit of a rider trail (not a world wall): the cycle rides through. A plan does not
				// spend it on the own trail: that closes a loop. The body test comes after the trail hit, without the
				// shield: a rider body near the hit crashes the cycle.
				const float fTrail = CastAxis(c.x, c.z, c.nHeading, fStep + 10.0f, aSim, false, true);
				bool bBodyNear = false;
				for (size_t j = 1; j < aSim.size() && !bBodyNear; ++j)
					bBodyNear = !aSim[j].bDead && fabsf(aSim[j].x - c.x) + fabsf(aSim[j].z - c.z) < kShieldBodyGap;
				if (fTrail >= 0.0f && fTrail <= fHit + 10.0f && !bBodyNear)
				{
					c.bShield = false;
					plan.bShieldSpent = true;
					bLeg1 = false;
					fHit = -1.0f;
				}
			}
			const LTVector d = HeadingDir(c.nHeading);
			const float fGo = fHit >= 0.0f ? fHit : fStep;
			c.x += d.x * fGo;
			c.z += d.z * fGo;
			c.aPath.back().x1 = c.x;
			c.aPath.back().z1 = c.z;
			if (i == 0 && bLeg1) fLeg1 += fGo;
			const float fAdd = c.bNear ? LTMIN(c.fAddMax, c.fAdd + m_fAddUp * kSimStep) : LTMAX(0.0f, c.fAdd - m_fAddDown * kSimStep);
			if (i == 0) c.fSpeed = LTMIN(c.fMaxSpeed, c.fSpeed - c.fAdd + c.fAccel * kSimStep) + fAdd;
			else c.fSpeed += fAdd - c.fAdd;
			c.fAdd = fAdd;
			if (fHit < 0.0f) continue;
			if (i != 0 && c.bShield)
			{
				// The shield takes one trail hit.
				c.bShield = false;
				continue;
			}
			c.bDead = true;
			c.fKillTime = fNow;
			if (i == 0) fDeath = fNow;
		}
		if (fDeath >= 0.0f) break;
		// The bodies: the model takes each touch of the local cycle as its crash. Between riders, the rider whose nose
		// is in the box of the other crashes (the server: the mover crashes).
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			SimCycle& r = aSim[i];
			if (r.bDead) continue;
			const float rx = bot.x - r.x, rz = bot.z - r.z;
			const LTVector vAlong = HeadingDir(r.nHeading);
			const float fAlong = fabsf(Dot2(rx, rz, vAlong)), fAcross = fabsf(Dot2(rx, rz, HeadingDir((r.nHeading + 1) & 3)));
			if (fAlong < kBodyAlong && fAcross < kBodyAcross)
			{
				// A shield crashes the other cycle (the server rule); a rider with a shield too: the local cycle crashes.
				if (bot.bShield && !r.bShield)
				{
					r.bDead = true;
					r.fKillTime = fNow;
					continue;
				}
				fDeath = fNow;
			}
			const float fDist = sqrtf(rx * rx + rz * rz);
			plan.fMinRider = LTMIN(plan.fMinRider, fDist);
			if (fDist < kNearDist) fNear += (kNearDist - fDist) / kNearDist;
			for (size_t j = 1; j < aSim.size(); ++j)
			{
				const SimCycle& o = aSim[j];
				if (j == i || o.bDead) continue;
				const float nx = r.x + vAlong.x * kRiderHalfLength - o.x, nz = r.z + vAlong.z * kRiderHalfLength - o.z;
				if (fabsf(nx) + fabsf(nz) > kRiderBodyAlong) continue;
				const LTVector vO = HeadingDir(o.nHeading);
				if (fabsf(Dot2(nx, nz, vO)) < kRiderHalfLength && fabsf(Dot2(nx, nz, HeadingDir((o.nHeading + 1) & 3))) < kRiderBodyAcross * 0.5f)
				{
					r.bDead = true;
					r.fKillTime = fNow;
					break;
				}
			}
		}
		// The powerups: the first cycle whose box reaches one takes it.
		for (int p = 0; p < nPowerups && fDeath < 0.0f; ++p)
		{
			if (aTaken[p]) continue;
			const SimPowerup& pu = m_aSimPowerups[p];
			for (size_t i = 0; i < aSim.size(); ++i)
			{
				const SimCycle& c = aSim[i];
				const float fReach = i == 0 ? kPickReach : kRiderPickReach;
				if (c.bDead || fabsf(c.x - pu.x) >= fReach || fabsf(c.z - pu.z) >= fReach) continue;
				aTaken[p] = true;
				if (i == 0 && plan.nPowerup < 0) plan.nPowerup = p;
				break;
			}
		}
		if (nStep + 1 == nPredictStep)
		{
			for (size_t i = 1; i < aSim.size() && nPredict < 8; ++i)
			{
				aPredict[nPredict][0] = (float)aSim[i].nId;
				aPredict[nPredict][1] = aSim[i].x;
				aPredict[nPredict][2] = aSim[i].z;
				++nPredict;
			}
		}
	}
	plan.fDeath = fDeath;
	if (fDeath >= 0.0f)
	{
		plan.fScore = kDeathScore + fDeath * 1000.0f;
		return false;
	}
	// The turns of the plan that continue a run of turns to the same side.
	float fRunCost = 0.0f;
	const int nSide1 = nMove == 0 ? 0 : (nMove == 1 ? -1 : 1);
	const int nFirstSide = nSide1 != 0 ? nSide1 : (nTurnStep >= 0 && nSecondMove != 0 ? (nSecondMove == 1 ? -1 : 1) : 0);
	const int nRun1 = nSide1 != 0 && nSide1 == m_nRunDir ? m_nRunLen : 0;
	if (nRun1 >= kRunTurns) fRunCost += kRunCost * (float)(nRun1 - kRunTurns + 1);
	if (nTurnStep >= 0 && nSecondMove != 0)
	{
		const int nSide2 = nSecondMove == 1 ? -1 : 1;
		const int nRun2 = nSide2 == nSide1 ? (nRun1 + 1) : (nSide1 == 0 && nSide2 == m_nRunDir ? m_nRunLen : 0);
		if (nRun2 >= kRunTurns) fRunCost += kRunCost * (float)(nRun2 - kRunTurns + 1);
	}
	// The kills. A plan with a run cost gets none: a predicted kill does not pay for a circle.
	if (fRunCost <= 0.0f)
	{
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			const SimCycle& r = aSim[i];
			if (!r.bDead || r.fKillTime < 0.0f) continue;
			plan.fKillValue += (kKillValue + kKillEarly * (1.0f - r.fKillTime / fHorizon)) * m_fKillScale;
			if (plan.nKillRider < 0 || r.fKillTime < plan.fKillTime)
			{
				plan.nKillRider = r.nId;
				plan.fKillTime = r.fKillTime;
			}
		}
	}
	float fEdge = 0.0f;
	const int nEnd = CellAt(bot.x, bot.z);
	if (nEnd >= 0 && m_aEdgeDist.size() == m_aCell.size() && m_aEdgeDist[nEnd] <= kEdgeCells) fEdge = kEdgeCost;
	const float fPowerup = plan.nPowerup >= 0 ? m_aSimPowerups[plan.nPowerup].fValue : 0.0f;
	plan.fScore = ScoreEnd(aSim, m_nPlanPocket, m_bPlanSealable) + plan.fKillValue + fPowerup - (plan.bShieldSpent ? kShieldSpend : 0.0f)
		- kTurnCost * (float)nTurns - kNearCost * fNear
		- LTMIN(fRunCost, kRunCostMax) - fEdge + (nFirstSide != 0 && m_nRunDir != 0 && nFirstSide != m_nRunDir ? kOtherSideBonus : 0.0f);
	return true;
}

void CLightCycleArena::Search(std::vector<SimCycle>& aStart, const float aFront[3], bool bTurnOk, float fNow, SearchResult& result)
{
	const std::chrono::steady_clock::time_point tStart = std::chrono::steady_clock::now();
	result.bDone = true;
	result.nPlans = 0;
	result.nMove = 0;
	result.nTurnStep = -1;
	result.nSecondMove = 0;
	result.nPredict = 0;
	result.nPocket = -1;
	result.bSealable = false;
	result.fKillValue = 0.0f;
	result.fKillChance = 0.0f;
	result.nKillRider = -1;
	result.fKillTime = -1.0f;
	result.nVariants = 0;
	result.bCommit = false;
	result.fTurnAt = -1.0f;
	result.nPowerup = -1;
	result.bShieldSpent = false;
	result.bTurbo = false;
	result.szTurboWhy = "";
	if (aStart[0].fAccel <= 0.0f) aStart[0].fAccel = kAccel;
	// A rider near a trail at the start holds about half of the add (the time it rode there is not known).
	for (size_t i = 1; i < aStart.size(); ++i)
	{
		SimCycle& r = aStart[i];
		r.bNear = CastAxis(r.x, r.z, (r.nHeading + 1) & 3, m_fNearDist, aStart, false) >= 0.0f
			|| CastAxis(r.x, r.z, (r.nHeading + 3) & 3, m_fNearDist, aStart, false) >= 0.0f;
		if (r.bNear) r.fAdd = 0.5f * r.fAddMax;
	}

	struct Candidate
	{
		int		nMove, nTurnStep, nSecond;
		bool	bCommit;
		int		nKillRuns;	// the runs of the variant check that kill (-1: not checked)
		PlanResult	plan;
		int		nPocket;
		bool	bSealable;
		int		nPredict;
		float	aPredict[8][3];
	};
	std::vector<Candidate> aCand;
	aCand.reserve(48);
	std::vector<SimCycle> aSim;
	for (int m = 0; m < 3; ++m)
	{
		result.aScore[m] = -1.0e9f;
		result.aDeath[m] = -1.0f;
		if (aFront[m] < 16.0f) continue;
		const int nTurnPlans = (int)(sizeof(kTurnSteps) / sizeof(kTurnSteps[0]));
		for (int k = -1; k < nTurnPlans; ++k)
		{
			for (int nSecond = (k < 0 ? 0 : 1); nSecond <= (k < 0 ? 0 : 2); ++nSecond)
			{
				Candidate cand;
				cand.nMove = m;
				cand.nTurnStep = k < 0 ? -1 : kTurnSteps[k];
				cand.nSecond = nSecond;
				cand.bCommit = false;
				cand.nKillRuns = -1;
				aCand.push_back(cand);
			}
		}
	}
	// The rest of the last kill plan: ride on, then its second turn at its time.
	if (m_commit.bOn && aFront[0] >= 16.0f)
	{
		const int nStep = (int)((m_commit.fTurnTime - fNow) / kSimStep + 0.5f);
		if (nStep >= 1 && nStep < kSimSteps)
		{
			Candidate cand;
			cand.nMove = 0;
			cand.nTurnStep = nStep;
			cand.nSecond = m_commit.nSecondMove;
			cand.bCommit = true;
			cand.nKillRuns = -1;
			aCand.push_back(cand);
		}
	}
	for (size_t i = 0; i < aCand.size(); ++i)
	{
		Candidate& cand = aCand[i];
		aSim = aStart;
		SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, cand.plan, cand.aPredict, cand.nPredict);
		cand.nPocket = m_nPlanPocket;
		cand.bSealable = m_bPlanSealable;
		if (cand.bCommit && cand.plan.nKillRider >= 0) cand.plan.fScore += kCommitBonus;
		++result.nPlans;
	}
	// The plans with a kill: again with the riders faster and slower. The kill counts for the part of the runs that
	// kill; a crash of the local cycle in any run is the crash of the plan.
	for (int v = 0; v < kVariantPlans; ++v)
	{
		int nBest = -1;
		for (size_t i = 0; i < aCand.size(); ++i)
		{
			const PlanResult& p = aCand[i].plan;
			if (aCand[i].nKillRuns >= 0 || p.fKillValue <= 0.0f || p.fDeath >= 0.0f) continue;
			if (nBest < 0 || p.fScore > aCand[nBest].plan.fScore) nBest = (int)i;
		}
		if (nBest < 0) break;
		Candidate& cand = aCand[nBest];
		float fKill = cand.plan.fKillValue, fWorst = cand.plan.fScore;
		int nKillRuns = 1;
		for (int s = -1; s <= 1; s += 2)
		{
			aSim = aStart;
			for (size_t i = 1; i < aSim.size(); ++i)
			{
				aSim[i].fSpeed *= 1.0f + kVariantSpeed * (float)s;
				aSim[i].fAddMax *= 1.0f + kVariantSpeed * (float)s;
			}
			PlanResult p;
			float aPredict[8][3];
			int nPredict;
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, p, aPredict, nPredict);
			++result.nPlans;
			if (p.fDeath >= 0.0f) fWorst = LTMIN(fWorst, p.fScore);
			fKill += p.fKillValue;
			if (p.fKillValue > 0.0f) ++nKillRuns;
		}
		// The second turn kLateSteps later: a frame can come after the turn time. The kill does not count here.
		if (cand.nTurnStep >= 0 && cand.nTurnStep + kLateSteps < kSimSteps)
		{
			aSim = aStart;
			PlanResult p;
			float aPredict[8][3];
			int nPredict;
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep + kLateSteps, cand.nSecond, aFront, p, aPredict, nPredict);
			++result.nPlans;
			if (p.fDeath >= 0.0f) fWorst = LTMIN(fWorst, p.fScore);
		}
		++result.nVariants;
		const float fMean = fKill / 3.0f;
		cand.plan.fScore = fWorst <= kDeathScore + 1.0e4f ? fWorst : cand.plan.fScore - cand.plan.fKillValue + fMean;
		cand.plan.fDeath = fWorst <= kDeathScore + 1.0e4f ? (fWorst - kDeathScore) / 1000.0f : -1.0f;
		cand.plan.fKillValue = fMean;
		cand.nKillRuns = nKillRuns;
	}
	float fBest = -1.0e9f;
	int nBest = -1;
	for (size_t i = 0; i < aCand.size(); ++i)
	{
		const Candidate& cand = aCand[i];
		const int m = cand.nMove;
		if (cand.plan.fScore > result.aScore[m])
		{
			result.aScore[m] = cand.plan.fScore;
			result.aDeath[m] = cand.plan.fDeath;
		}
		if (cand.plan.fScore > fBest)
		{
			fBest = cand.plan.fScore;
			nBest = (int)i;
		}
	}
	// A held turbo: the plans near a rider (or, if each plan crashes, the best ones) again with the turbo now.
	if (m_bHoldTurbo && nBest >= 0)
	{
		const float fNormal = aCand[nBest].plan.fScore;
		const bool bAllCrash = fNormal <= kDeathScore + 1.0e4f;
		std::vector<int> aPick;
		for (int k = 0; k < kTurboPlans; ++k)
		{
			int nPick = -1;
			for (size_t i = 0; i < aCand.size(); ++i)
			{
				if (std::find(aPick.begin(), aPick.end(), (int)i) != aPick.end()) continue;
				if (!bAllCrash && aCand[i].plan.fMinRider > 2000.0f) continue;
				if (nPick < 0 || aCand[i].plan.fScore > aCand[nPick].plan.fScore) nPick = (int)i;
			}
			if (nPick < 0) break;
			aPick.push_back(nPick);
		}
		int nTurbo = -1;
		Candidate turbo;
		for (size_t k = 0; k < aPick.size(); ++k)
		{
			Candidate cand = aCand[aPick[k]];
			aSim = aStart;
			aSim[0].fMaxSpeed = m_fTurboMax;
			aSim[0].fAccel = m_fTurboAccel;
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, cand.plan, cand.aPredict, cand.nPredict);
			cand.nPocket = m_nPlanPocket;
			cand.bSealable = m_bPlanSealable;
			cand.nKillRuns = -1;
			++result.nPlans;
			if (cand.plan.fDeath >= 0.0f) continue;
			const bool bGain = bAllCrash || (cand.plan.nKillRider >= 0 && cand.plan.fScore > fNormal + kTurboGain);
			if (bGain && (nTurbo < 0 || cand.plan.fScore > turbo.plan.fScore))
			{
				nTurbo = aPick[k];
				turbo = cand;
			}
		}
		if (nTurbo >= 0)
		{
			result.bTurbo = true;
			result.szTurboWhy = bAllCrash ? "escape: each plan crashes without the turbo, one lives with it" : "a kill with the turbo";
			aCand.push_back(turbo);
			nBest = (int)aCand.size() - 1;
		}
	}
	if (nBest >= 0)
	{
		const Candidate& cand = aCand[nBest];
		result.nMove = cand.nMove;
		result.nPowerup = cand.plan.nPowerup;
		result.bShieldSpent = cand.plan.bShieldSpent;
		result.nTurnStep = cand.nTurnStep;
		result.nSecondMove = cand.nSecond;
		result.nPocket = cand.nPocket;
		result.bSealable = cand.bSealable;
		result.bCommit = cand.bCommit;
		result.fTurnAt = cand.nTurnStep >= 0 && cand.nSecond != 0 ? fNow + (float)cand.nTurnStep * kSimStep : -1.0f;
		result.nKillRider = cand.plan.nKillRider;
		result.fKillTime = cand.plan.fKillTime;
		result.fKillValue = cand.plan.fKillValue;
		result.fKillChance = cand.nKillRuns >= 0 ? (float)cand.nKillRuns / 3.0f : (cand.plan.fKillValue > 0.0f ? 1.0f : 0.0f);
		result.nPredict = cand.nPredict;
		memcpy(result.aPredict, cand.aPredict, sizeof(result.aPredict));
	}
	// A turn soon after the last one waits while the straight move lives.
	if (!bTurnOk && result.nMove != 0 && result.aDeath[0] < 0.0f && result.aScore[0] > -1.0e8f) result.nMove = 0;
	result.fMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tStart).count();
}
