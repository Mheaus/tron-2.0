#include "Stdafx.h"
#include "LightCycleAutopilot.h"
#include "LightCycleClientMgr.h"
#include "CommandIDs.h"
#include "LightCycleShared.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "GameClientShell.h"
#include "ClientUtilities.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

namespace
{
	const float kReactTime		= 0.12f;	// the front sensor looks this many seconds ahead
	const float kMinTurnGap		= 0.25f;	// seconds between two turns, except with the front blocked
	const float kWanderMin		= 1.5f;		// seconds between two free turns
	const float kWanderMax		= 5.0f;
	const float kWanderFreeTime	= 1.0f;		// a free turn needs this many seconds of free road on its side
	const float kFarSensorScale	= 10.0f;	// as the AI far side sensors: FrontSensorDist * 10
	const float kLongSense		= 20000.0f;	// a turn compares the free road of the two sides up to this distance
	const float kOpenSideChance	= 0.75f;	// a free turn goes to the more open side with this chance
	const float kRiderAheadTime	= 0.4f;		// a rider in the lane band up to this many seconds of road ahead,
	const float kRiderBehind	= 300.0f;	// or up to this distance behind, makes the cycle turn away
	const float kRiderLaneWidth	= 400.0f;

	const float kGoalReached	= 400.0f;	// a waypoint nearer than this is reached
	const float kGoalAhead		= 0.5f;		// the goal is ahead if its direction is within 60 degrees of the heading
	const float kMaxTurnFrame	= 1.0f / 30.0f;	// the turn point uses at most this frame time: a frame hitch is not the next frame
	const float kDodgeDist		= 256.0f;	// a dodge goes this far to the side before the cycle takes the route direction again
	const float kMaxDodgeDist	= 768.0f;	// farther from the route, the next points do not fit the place of the cycle

	// Right after a turn the sensor starts inside the wide head of the own trail and reads 0: that is behind.
	bool IsBlocked(float fFree, float fDist)
	{
		return fFree > 8.0f && fFree < fDist;
	}

	LTVector YawDir(float fYaw)
	{
		return LTVector(sinf(fYaw), 0.0f, cosf(fYaw));
	}
}

CLightCycleAutopilot::CLightCycleAutopilot()
{
	m_nLeg = -1;
	m_nNext = 0;
	m_nExitLeg = -1;
	m_nRides = 0;
	m_fMaxSideError = 0.0f;
	m_nDodge = 0;
	m_fLastTurnTime = -1.0f;
	m_fNextWanderTime = -1.0f;
}

bool CLightCycleAutopilot::IsEnabled()
{
	static const char* s_szAutopilot = getenv("LT_LC_AUTOPILOT");
	return s_szAutopilot && atoi(s_szAutopilot) != 0;
}

void CLightCycleAutopilot::Reset()
{
	m_fLastTurnTime = -1.0f;
	m_fNextWanderTime = -1.0f;
	if (!IsEnabled()) return;
	// A new ride (a race or a retry) has its exit locked again: the test sets the goal after the unlock.
	g_pLTClient->RunConsoleString("LTAutopilotGoal \"\"");
	g_pLTClient->RunConsoleString("LTAutopilotLeg \"\"");

	// The route starts at the start point of the level: a retry starts at a checkpoint, off the route.
	m_nRides++;
	m_nLeg = -1;
	m_nExitLeg = -1;
	m_nDodge = 0;
	m_sLegCmd.clear();
	if (!getenv("LT_LC_ROUTE")) return;
	if (m_nRides > 1)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: ride %d starts off the route; the route stops", m_nRides);
		return;
	}
	if (LoadRoute()) StartLeg(0);
}

void CLightCycleAutopilot::Update(CLightCycleClientMgr& cycleMgr)
{
	const LIGHTCYCLE_TYPE* pType = cycleMgr.GetLocalType();
	if (!pType) return;

	if (m_nLeg >= 0)
	{
		if (cycleMgr.GetLocalPowerup() != kLCPowerup_None) cycleMgr.ActivatePowerup();
		UpdateRoute(cycleMgr);
		if (m_nLeg >= 0) return;
	}

	float fNow = g_pLTClient->GetTime();
	if (m_fNextWanderTime < 0.0f) m_fNextWanderTime = fNow + GetRandom(kWanderMin, kWanderMax);

	if (cycleMgr.GetLocalPowerup() != kLCPowerup_None) cycleMgr.ActivatePowerup();

	float fSpeed = cycleMgr.GetLocalSpeed();
	float fMove = fSpeed * g_pGameClientShell->GetFrameTime();
	float fYaw = g_pPlayerMgr->GetPlayerYaw();
	float fFrontDist = LTMAX(3.0f * fMove, fSpeed * kReactTime);
	float fSideDist = pType->fFrontSensorDist * kFarSensorScale;

	float fFrontFree = cycleMgr.SenseLocal(YawDir(fYaw), fFrontDist);
	bool bFrontBlocked = fFrontFree < fFrontDist;
	bool bMayTurn = m_fLastTurnTime < 0.0f || fNow - m_fLastTurnTime >= kMinTurnGap;

	// A rider near and ahead can cut across the road: turn away from its side.
	LTVector vRider;
	bool bRiderNear = false;
	if (bMayTurn && cycleMgr.GetNearestRider(vRider))
	{
		LTVector vToRider = vRider - cycleMgr.GetLocalFloorPoint();
		vToRider.y = 0.0f;
		float fAhead = vToRider.Dot(YawDir(fYaw));
		float fSide = vToRider.Dot(YawDir(fYaw + MATH_HALFPI));
		bRiderNear = fabsf(fSide) < kRiderLaneWidth && fAhead > -kRiderBehind && fAhead < fSpeed * kRiderAheadTime;
		if (bRiderNear)
		{
			bool bRiderRight = fSide > 0.0f;
			float fAway = cycleMgr.SenseLocal(YawDir(fYaw + (bRiderRight ? -MATH_HALFPI : MATH_HALFPI)), kLongSense);
			if (fAway >= fSpeed * kWanderFreeTime)
			{
				Turn(cycleMgr, !bRiderRight, "rider near");
				return;
			}
		}
	}

	LTVector vGoal;
	bool bGoal = GetGoal(cycleMgr.GetLocalFloorPoint(), vGoal);
	if (bGoal && !bFrontBlocked && bMayTurn)
	{
		LTVector vToGoal = vGoal - cycleMgr.GetLocalFloorPoint();
		vToGoal.y = 0.0f;
		float fGoalDist = vToGoal.Mag();
		float fAhead = vToGoal.Dot(YawDir(fYaw));
		float fSide = vToGoal.Dot(YawDir(fYaw + MATH_HALFPI));
		if (fAhead < kGoalAhead * fGoalDist)
		{
			bool bRight = fSide > 0.0f;
			float fFree = cycleMgr.SenseLocal(YawDir(fYaw + (bRight ? MATH_HALFPI : -MATH_HALFPI)), kLongSense);
			if (fFree >= LTMIN(fabsf(fSide), fSpeed * kWanderFreeTime))
			{
				Turn(cycleMgr, bRight, "goal");
			}
		}
		if (!bFrontBlocked) return;
	}

	if (!bFrontBlocked && !(bMayTurn && fNow >= m_fNextWanderTime)) return;

	float fRight = cycleMgr.SenseLocal(YawDir(fYaw + MATH_HALFPI), kLongSense);
	float fLeft = cycleMgr.SenseLocal(YawDir(fYaw - MATH_HALFPI), kLongSense);

	if (bFrontBlocked)
	{
		// A side with less road than the front only makes the cycle turn again at the next frame.
		if (LTMAX(fRight, fLeft) > fFrontFree) Turn(cycleMgr, fRight >= fLeft, "front blocked");
		return;
	}

	m_fNextWanderTime = fNow + GetRandom(kWanderMin, kWanderMax);
	bool bRight = (fRight >= fLeft) == (GetRandom(0.0f, 1.0f) < kOpenSideChance);
	float fFree = bRight ? fRight : fLeft;
	if (fFree >= LTMIN(fSideDist, fSpeed * kWanderFreeTime))
	{
		Turn(cycleMgr, bRight, "free turn");
	}
}

// LTAutopilotGoal = "x z [x z ...]": waypoints on the floor. A reached waypoint is dropped from the variable.
bool CLightCycleAutopilot::GetGoal(const LTVector& vPos, LTVector& vGoal)
{
	char szGoal[256] = "";
	GetConsoleString("LTAutopilotGoal", szGoal, "");
	float fX = 0.0f, fZ = 0.0f;
	int nUsed = 0;
	if (sscanf(szGoal, " %f %f%n", &fX, &fZ, &nUsed) < 2) return false;

	vGoal = LTVector(fX, vPos.y, fZ);
	if (vGoal.Dist(vPos) < kGoalReached)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot reaches the waypoint (%.0f %.0f)", fX, fZ);
		char szCmd[300];
		snprintf(szCmd, sizeof(szCmd), "LTAutopilotGoal \"%s\"", szGoal + nUsed);
		g_pLTClient->RunConsoleString(szCmd);
	}
	return true;
}

void CLightCycleAutopilot::Turn(CLightCycleClientMgr& cycleMgr, bool bRight, const char* szReason)
{
	m_fLastTurnTime = g_pLTClient->GetTime();
	if (cycleMgr.IsDebug())
	{
		LTVector vPoint = cycleMgr.GetLocalFloorPoint();
		g_pLTClient->CPrint("LTCYCLE autopilot turns %s (%s) at (%.0f %.0f)", bRight ? "right" : "left", szReason, vPoint.x, vPoint.z);
	}
	g_pPlayerMgr->GetMoveMgr()->GetVehicleMgr()->OnCommandOn(bRight ? COMMAND_ID_RIGHT : COMMAND_ID_LEFT);
}


bool CLightCycleAutopilot::LoadRoute()
{
	const char* szFile = getenv("LT_LC_ROUTE");
	FILE* pFile = fopen(szFile, "r");
	if (!pFile)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: cannot read %s", szFile);
		return false;
	}
	m_aLegs.clear();
	char szLine[4096];
	while (fgets(szLine, sizeof(szLine), pFile))
	{
		char* szBar = strchr(szLine, '|');
		if (!szBar) continue;
		RouteLeg leg;
		leg.sName.assign(szLine, szBar - szLine);
		const char* szPts = szBar + 1;
		leg.bLoop = strncmp(szPts, "loop ", 5) == 0;
		leg.bExit = strncmp(szPts, "exit ", 5) == 0;
		if (leg.bLoop || leg.bExit) szPts += 5;
		float fX, fZ;
		int nUsed;
		while (sscanf(szPts, " %f %f%n", &fX, &fZ, &nUsed) == 2)
		{
			leg.aPoints.push_back(LTVector(fX, 0.0f, fZ));
			szPts += nUsed;
		}
		if (leg.aPoints.size() < 2)
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s has no points; the route ends before it", leg.sName.c_str());
			break;
		}
		m_aLegs.push_back(leg);
	}
	fclose(pFile);
	g_pLTClient->CPrint("LTCYCLE autopilot route: %d legs from %s", (int)m_aLegs.size(), szFile);
	return !m_aLegs.empty();
}

void CLightCycleAutopilot::StartLeg(int nLeg)
{
	m_nLeg = nLeg < (int)m_aLegs.size() ? nLeg : -1;
	if (m_nLeg < 0)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: end of the route");
		return;
	}
	// A plain leg starts at the cycle (its first point); a loop starts at its first corner.
	const RouteLeg& leg = m_aLegs[m_nLeg];
	m_nNext = leg.bLoop ? 0 : 1;
	g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s%s", leg.sName.c_str(), leg.bLoop ? " (loop)" : "");
}

// The cycle goes straight to the next point; at the point it turns to the point after it. The turn comes in the
// frame in which the point is less than half a frame move ahead.
void CLightCycleAutopilot::UpdateRoute(CLightCycleClientMgr& cycleMgr)
{
	char szLeg[64] = "";
	GetConsoleString("LTAutopilotLeg", szLeg, "");
	if (!szLeg[0]) m_sLegCmd.clear();
	if (szLeg[0] && m_sLegCmd != szLeg)
	{
		m_sLegCmd = szLeg;
		int nFound = -1;
		for (size_t i = 0; i < m_aLegs.size(); i++) if (m_aLegs[i].sName == szLeg) nFound = (int)i;
		if (nFound < 0)
			g_pLTClient->CPrint("LTCYCLE autopilot route: no leg %s", szLeg);
		else if (m_aLegs[nFound].bExit && m_aLegs[m_nLeg].bLoop)
			m_nExitLeg = nFound;
		else
			StartLeg(nFound);
		if (m_nLeg < 0) return;
	}

	const RouteLeg& leg = m_aLegs[m_nLeg];
	float fYaw = g_pPlayerMgr->GetPlayerYaw();
	LTVector vDir = YawDir(fYaw), vRight = YawDir(fYaw + MATH_HALFPI);
	LTVector vPos = cycleMgr.GetLocalFloorPoint();
	vPos.y = 0.0f;
	float fSpeed = cycleMgr.GetLocalSpeed();
	float fMove = fSpeed * LTMIN(g_pGameClientShell->GetFrameTime(), kMaxTurnFrame);

	const LTVector& vPoint = leg.aPoints[m_nNext];
	LTVector vTo = vPoint - vPos;
	float fAhead = vTo.Dot(vDir);

	// A trail that is not on the map (a rider) can cross the route: go to the side, then take the route
	// direction again. The next turn point corrects the offset along its axis.
	float fFrontDist = LTMAX(3.0f * fMove, fSpeed * kReactTime);
	if (m_nDodge)
	{
		LTVector vGone = vPos - m_vDodgeStart;
		bool bFrontBlocked = IsBlocked(cycleMgr.SenseLocal(vDir, fFrontDist), fFrontDist);
		if ((vGone.Mag() >= kDodgeDist || bFrontBlocked) && cycleMgr.SenseLocal(m_vDodgeDir, fSpeed * 0.5f) >= fSpeed * 0.5f)
		{
			Turn(cycleMgr, m_nDodge < 0, "route again");
			g_pLTClient->CPrint("LTCYCLE autopilot route: back on the route direction %.0f units to the side", vGone.Mag());
			m_nDodge = 0;
		}
		else if (bFrontBlocked || vGone.Mag() > kMaxDodgeDist)
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: %s during a dodge at (%.0f %.0f); the route stops", bFrontBlocked ? "blocked" : "too far", vPos.x, vPos.z);
			m_nLeg = -1;
		}
		return;
	}
	if (fAhead > fFrontDist && IsBlocked(cycleMgr.SenseLocal(vDir, fFrontDist), fFrontDist))
	{
		float fRight = cycleMgr.SenseLocal(vRight, kLongSense);
		float fLeft = cycleMgr.SenseLocal(-vRight, kLongSense);
		if (LTMAX(fRight, fLeft) < kDodgeDist)
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: blocked at (%.0f %.0f), no room to dodge; the route stops", vPos.x, vPos.z);
			m_nLeg = -1;
			return;
		}
		m_nDodge = fRight >= fLeft ? 1 : -1;
		m_vDodgeDir = vDir;
		m_vDodgeStart = vPos;
		g_pLTClient->CPrint("LTCYCLE autopilot route: dodge %s at (%.0f %.0f) before (%.0f %.0f)", m_nDodge > 0 ? "right" : "left", vPos.x, vPos.z, vPoint.x, vPoint.z);
		Turn(cycleMgr, m_nDodge > 0, "dodge");
		return;
	}
	float fSide = fabsf(vTo.Dot(vRight));
	if (fSide > m_fMaxSideError && fAhead < 2000.0f)
	{
		m_fMaxSideError = fSide;
		if (fSide > 48.0f) g_pLTClient->CPrint("LTCYCLE autopilot route: %.0f units beside the route before (%.0f %.0f)", fSide, vPoint.x, vPoint.z);
	}
	if (fAhead > 0.5f * fMove) return;

	// The point is reached.
	if (cycleMgr.IsDebug()) g_pLTClient->CPrint("LTCYCLE autopilot route: point (%.0f %.0f) at (%.0f %.0f)", vPoint.x, vPoint.z, vPos.x, vPos.z);
	m_fMaxSideError = 0.0f;
	const LTVector* pNext = NULL;
	if (m_nExitLeg >= 0 && vPoint.DistSqr(m_aLegs[m_nExitLeg].aPoints[0]) < 1.0f)
	{
		StartLeg(m_nExitLeg);
		m_nExitLeg = -1;
		pNext = &m_aLegs[m_nLeg].aPoints[1];
	}
	else if (m_nNext + 1 < leg.aPoints.size())
	{
		pNext = &leg.aPoints[++m_nNext];
	}
	else if (leg.bLoop)
	{
		m_nNext = 0;
		pNext = &leg.aPoints[0];
	}
	else
	{
		int nNextLeg = m_nLeg + 1;
		if (nNextLeg < (int)m_aLegs.size() && m_aLegs[nNextLeg].bExit)
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s ends; the exit leg %s needs a loop", leg.sName.c_str(), m_aLegs[nNextLeg].sName.c_str());
			m_nLeg = -1;
			return;
		}
		StartLeg(nNextLeg);
		if (m_nLeg < 0) return;
		const RouteLeg& nextLeg = m_aLegs[m_nLeg];
		pNext = &nextLeg.aPoints[m_nNext];
	}

	LTVector vNew = *pNext - vPoint;
	vNew.y = 0.0f;
	if (vNew.MagSqr() < 1.0f) return;
	vNew.Normalize();
	if (vNew.Dot(vDir) > 0.7f) return;
	if (vNew.Dot(vDir) < -0.7f)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: U-turn asked at (%.0f %.0f); the route stops", vPoint.x, vPoint.z);
		m_nLeg = -1;
		return;
	}
	Turn(cycleMgr, vNew.Dot(vRight) > 0.0f, "route");
}
