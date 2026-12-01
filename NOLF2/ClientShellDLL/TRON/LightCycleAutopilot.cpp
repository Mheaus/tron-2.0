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

	LTVector YawDir(float fYaw)
	{
		return LTVector(sinf(fYaw), 0.0f, cosf(fYaw));
	}
}

CLightCycleAutopilot::CLightCycleAutopilot()
{
	Reset();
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
	// A new ride (a race or a retry) has its exit locked again: the test sets the goal after the unlock.
	if (IsEnabled()) g_pLTClient->RunConsoleString("LTAutopilotGoal \"\"");
}

void CLightCycleAutopilot::Update(CLightCycleClientMgr& cycleMgr)
{
	const LIGHTCYCLE_TYPE* pType = cycleMgr.GetLocalType();
	if (!pType) return;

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
