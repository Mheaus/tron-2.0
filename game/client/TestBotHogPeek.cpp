#include "Stdafx.h"
#include "TestBot.h"
#include <stdarg.h>
#include <stdio.h>

// hogpeek on|off (on by default): after each shot (vector or disc) at a hog that can shoot, the player steps to the
// nearest spot within kPeekReach that no hog sees, waits there for the next shot, then steps back to fire.
namespace
{
	const float kPeekReach		= 192.0f;
	const float kPeekHideFor	= 1.2f;		// a hog burst: 4 vectors, then a locked fire animation
	const float kPeekStepMax	= 2.0f;		// a step that takes longer ends the peek
	const float kPeekArrive		= 24.0f;
	const float kPeekSearchEvery = 1.0f;

	std::string PeekFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool PeekRayBlocked(const LTVector& vFrom, const LTVector& vTo)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
		return g_pLTClient->IntersectSegment(&query, &info) ? true : false;
	}
}

CTestBot::Status CTestBot::HogPeekCommand(const std::vector<std::string>& a, std::string& sResult)
{
	// Persistent, so the guard fights take it too.
	if (a.size() != 1 || (a[0] != "on" && a[0] != "off"))
	{
		sResult = "usage: hogpeek on|off";
		return kFail;
	}
	m_bHogPeek = a[0] == "on";
	sResult = PeekFormat("hog peek %s", m_bHogPeek ? "on" : "off");
	return kOk;
}
bool CTestBot::FindHogHide(const LTVector& vPos, const LTVector& vDims, LTVector& vHide)
{
	const LTVector vFeet(vPos.x, vPos.y - vDims.y, vPos.z);
	float fBest = -1.0f;
	for (int r = 1; r <= 4; ++r)
	{
		const float fR = kPeekReach * (float)r / 4.0f;
		for (int d = 0; d < 16; ++d)
		{
			const float fYaw = (float)d * MATH_PI / 8.0f;
			const LTVector vDir(sinf(fYaw), 0.0f, cosf(fYaw));
			if (!HasFloorAhead(vDir, 64.0f, fR)) continue;
			const LTVector vSpot = vFeet + vDir * fR;
			if (PeekRayBlocked(vPos, vSpot + LTVector(0.0f, vDims.y, 0.0f))) continue;
			if (HogSeesSpot(vSpot)) continue;
			if (fBest < 0.0f || fR < fBest)
			{
				fBest = fR;
				vHide = vSpot;
			}
		}
		if (fBest > 0.0f) return true;
	}
	return false;
}

void CTestBot::HoldMoveTo(const LTVector& vPos, const LTVector& vGoal)
{
	LTVector vTo = vGoal - vPos;
	vTo.y = 0.0f;
	if (vTo.MagSqr() < 1.0f) return;
	const float fRel = atan2f(vTo.x, vTo.z) - m_fYaw;
	const float fFwd = cosf(fRel), fRight = sinf(fRel);
	if (fabsf(fFwd) > 0.38f) Hold(fFwd > 0.0f ? COMMAND_ID_FORWARD : COMMAND_ID_REVERSE);
	if (fabsf(fRight) > 0.38f) Hold(fRight > 0.0f ? COMMAND_ID_STRAFE_RIGHT : COMMAND_ID_STRAFE_LEFT);
}

bool CTestBot::HogPeek(const std::string& sId, const LTVector& vPos, const LTVector& vDims, const ThreatInfo* pTarget, bool& bHoldFire)
{
	bHoldFire = false;
	const float fNow = Now();
	const LTVector vFeet(vPos.x, vPos.y - vDims.y, vPos.z);
	if (!m_bHogPeek || m_Fight.bNoHog || (m_Fight.bNoCover && !m_Fight.bPeekNoCover) || !pTarget || !IsHog(*pTarget) || !pTarget->bCanShoot)
	{
		m_Fight.nPeekState = 0;
		return false;
	}
	if (m_Fight.nPeekState == 0)
	{
		// A new shot: hide until the next one.
		if (m_Fight.fLastShot <= m_Fight.fPeekShot || fNow - m_Fight.fLastShot < 0.35f) return false;
		m_Fight.fPeekShot = m_Fight.fLastShot;
		if (fNow - m_Fight.fPeekSearch < kPeekSearchEvery && !m_Fight.bPeekHideFound) return false;
		m_Fight.fPeekSearch = fNow;
		m_Fight.bPeekHideFound = FindHogHide(vPos, vDims, m_Fight.vPeekHide);
		if (!m_Fight.bPeekHideFound)
		{
			if (!m_Fight.mapLogged["hog peek none"])
			{
				m_Fight.mapLogged["hog peek none"] = true;
				Log(sId, "info", PeekFormat("hog peek: no spot within %.0f that no hog sees, at (%.0f %.0f %.0f): the player stays", kPeekReach, vFeet.x, vFeet.y, vFeet.z));
			}
			return false;
		}
		m_Fight.vPeekShoot = vFeet;
		m_Fight.nPeekState = 1;
		m_Fight.fPeekStep = fNow;
		m_Fight.nPeeks++;
		if (m_Fight.nPeeks <= 3 || m_Fight.nPeeks % 10 == 0)
			Log(sId, "info", PeekFormat("hog peek %d: after the shot at %s, hide at (%.0f %.0f %.0f), %.0f away, for %.1f s", m_Fight.nPeeks, pTarget->sName.c_str(),
				m_Fight.vPeekHide.x, m_Fight.vPeekHide.y, m_Fight.vPeekHide.z, vFeet.Dist(m_Fight.vPeekHide), kPeekHideFor));
	}
	bHoldFire = true;
	if (m_Fight.nPeekState == 1)
	{
		const float fAway = sqrtf((vFeet.x - m_Fight.vPeekHide.x) * (vFeet.x - m_Fight.vPeekHide.x) + (vFeet.z - m_Fight.vPeekHide.z) * (vFeet.z - m_Fight.vPeekHide.z));
		if (fAway > kPeekArrive && fNow - m_Fight.fPeekStep < kPeekStepMax) HoldMoveTo(vFeet, m_Fight.vPeekHide);
		if (fNow - m_Fight.fPeekStep > kPeekHideFor && (fAway <= kPeekArrive || fNow - m_Fight.fPeekStep > kPeekStepMax))
		{
			m_Fight.nPeekState = 2;
			m_Fight.fPeekStep = fNow;
		}
		return true;
	}
	const float fBack = sqrtf((vFeet.x - m_Fight.vPeekShoot.x) * (vFeet.x - m_Fight.vPeekShoot.x) + (vFeet.z - m_Fight.vPeekShoot.z) * (vFeet.z - m_Fight.vPeekShoot.z));
	if (fBack <= kPeekArrive || fNow - m_Fight.fPeekStep > kPeekStepMax)
	{
		m_Fight.nPeekState = 0;
		bHoldFire = false;
		return false;
	}
	HoldMoveTo(vFeet, m_Fight.vPeekShoot);
	return true;
}
