#include "Stdafx.h"
#include "LightCycleAutopilot.h"
#include "LightCycleClientMgr.h"
#include "CommandIDs.h"
#include "LightCycleShared.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "GameClientShell.h"
#include <stdlib.h>
#include <math.h>

namespace
{
	const float kReactTime		= 0.2f;		// the front sensor looks this many seconds ahead
	const float kMinTurnGap		= 0.25f;	// seconds between two turns, except with the front blocked
	const float kWanderMin		= 1.5f;		// seconds between two free turns
	const float kWanderMax		= 5.0f;
	const float kWanderFreeTime	= 1.0f;		// a free turn needs this many seconds of free road on its side
	const float kFarSensorScale	= 10.0f;	// as the AI far side sensors: FrontSensorDist * 10
	const float kLongSense		= 20000.0f;	// a turn compares the free road of the two sides up to this distance
	const float kOpenSideChance	= 0.75f;	// a free turn goes to the more open side with this chance
	const float kRiderNearTime	= 0.4f;		// a rider nearer than this many seconds of road makes the cycle turn away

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

	bool bFrontBlocked = cycleMgr.SenseLocal(YawDir(fYaw), fFrontDist) < fFrontDist;
	bool bMayTurn = m_fLastTurnTime < 0.0f || fNow - m_fLastTurnTime >= kMinTurnGap;

	// A rider near and ahead can cut across the road: turn away from its side.
	LTVector vRider;
	bool bRiderNear = false;
	if (bMayTurn && cycleMgr.GetNearestRider(vRider))
	{
		LTVector vToRider = vRider - cycleMgr.GetLocalFloorPoint();
		vToRider.y = 0.0f;
		bRiderNear = vToRider.Mag() < fSpeed * kRiderNearTime && vToRider.Dot(YawDir(fYaw)) > 0.0f;
		if (bRiderNear)
		{
			bool bRiderRight = vToRider.Dot(YawDir(fYaw + MATH_HALFPI)) > 0.0f;
			float fAway = cycleMgr.SenseLocal(YawDir(fYaw + (bRiderRight ? -MATH_HALFPI : MATH_HALFPI)), kLongSense);
			if (fAway >= fSpeed * kWanderFreeTime)
			{
				Turn(cycleMgr, !bRiderRight, "rider near");
				return;
			}
		}
	}

	if (!bFrontBlocked && !(bMayTurn && fNow >= m_fNextWanderTime)) return;

	float fRight = cycleMgr.SenseLocal(YawDir(fYaw + MATH_HALFPI), kLongSense);
	float fLeft = cycleMgr.SenseLocal(YawDir(fYaw - MATH_HALFPI), kLongSense);

	if (bFrontBlocked)
	{
		Turn(cycleMgr, fRight >= fLeft, "front blocked");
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
