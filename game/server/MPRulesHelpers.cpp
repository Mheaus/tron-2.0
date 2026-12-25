// ----------------------------------------------------------------------- //
//
// MODULE  : MPRulesHelpers.cpp
//
// PURPOSE : Start point rotation and countdown ticks that the retail Disc Arena and Derez rules share
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "MPRulesHelpers.h"
#include "ArenaStartPoint.h"
#include "PlayerObj.h"

namespace
{
	// Retail shell 0x100d9be0: a start point is blocked if it is in a box of twice the dims of another player.
	bool IsPositionBlocked(const LTVector& vPos, CPlayerObj* pExclude)
	{
		for (HCLIENT hClient = g_pLTServer->GetNextClient(LTNULL); hClient; hClient = g_pLTServer->GetNextClient(hClient))
		{
			CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hClient);
			if (!pPlayer || pPlayer == pExclude || !pPlayer->m_hObject)
				continue;
			LTVector vOther, vDims;
			g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vOther);
			g_pPhysicsLT->GetObjectDims(pPlayer->m_hObject, &vDims);
			const LTVector vDelta = vPos - vOther;
			if (fabsf(vDelta.x) <= 2.0f * vDims.x && fabsf(vDelta.y) <= 2.0f * vDims.y && fabsf(vDelta.z) <= 2.0f * vDims.z)
				return true;
		}
		return false;
	}
}

// Retail 0x1004c180, 0x1004c210 and 0x1004fae0.
ArenaStartPoint* PickRotatingStartPoint(const std::vector<ArenaStartPoint*>& lstPoints, uint32& nIndex, CPlayerObj* pPlayer)
{
	const uint32 nNum = (uint32)lstPoints.size();
	const uint32 nOld = nIndex;
	nIndex = nOld + 1;
	if (!nNum)
		return LTNULL;
	nIndex %= nNum;
	uint32 nTry = nOld;
	for (uint32 k = 0; k < nNum; k++)
	{
		nTry = (nTry + 1) % nNum;
		LTVector vPos;
		g_pLTServer->GetObjectPos(lstPoints[nTry]->m_hObject, &vPos);
		if (!IsPositionBlocked(vPos, pPlayer))
			break;
	}
	return lstPoints[nTry];
}

// Retail 0x1004dc90.
float NextCountdownTick(float fTime, float fStep, float fFloor)
{
	const float fNow = g_pLTServer->GetTime();
	float fPrev = fTime;
	float fCur = fTime;
	while (!(fCur <= fNow) && !(fCur <= fFloor))
	{
		fPrev = fCur;
		fCur -= fStep;
	}
	return fPrev;
}
