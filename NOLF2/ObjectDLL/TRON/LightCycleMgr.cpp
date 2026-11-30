#include "StdAfx.h"
#include "LightCycleMgr.h"
#include "LightCycleShared.h"
#include "LightCycleButeMgr.h"
#include "MsgIDs.h"
#include "PlayerObj.h"
#include <stdlib.h>

CLightCycleMgr* g_pLightCycleMgr = NULL;

namespace
{
	const float kAddDelay = 0.2f;

	// A missile that hits nothing ends after this time. Not taken from retail.
	const float kMissileLifeTime = 4.0f;
	// A missile that passes this near the floor point of a cycle hits it. Not taken from retail.
	const float kMissileHitRadius = 48.0f;
	const float kMissileHeight = 24.0f;
	const float kSpikeBehind = 16.0f;

	float DistanceXZ(const LTVector& v, const LTVector& a, const LTVector& b)
	{
		float abx = b.x - a.x, abz = b.z - a.z;
		float fLenSqr = abx * abx + abz * abz;
		float t = 0.0f;
		if (fLenSqr > 0.0f)
		{
			t = LTCLAMP(((v.x - a.x) * abx + (v.z - a.z) * abz) / fLenSqr, 0.0f, 1.0f);
		}
		float dx = v.x - (a.x + abx * t);
		float dz = v.z - (a.z + abz * t);
		return sqrtf(dx * dx + dz * dz);
	}

	struct ObjName
	{
		explicit ObjName(HOBJECT hObj) { szName[0] = '\0'; if (hObj) g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)); }
		char szName[64];
	};
}

CLightCycleMgr::CLightCycleMgr()
{
	m_bDebug = false;
	m_hLastHitOwner = LTNULL;
	m_nNextId = 0;
	m_nNextMissileId = 0;
}

bool CLightCycleMgr::Init()
{
	Term();
	g_pLightCycleMgr = this;
	m_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;
	CLightCycleButeMgr::Instance();
	return true;
}

void CLightCycleMgr::Term()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		debug_delete(m_Cyclists[i]);
	}
	m_Cyclists.clear();
	m_Missiles.clear();
	m_LooseWalls.Clear();
	if (g_pLightCycleMgr == this)
	{
		g_pLightCycleMgr = NULL;
	}
}

LTVector CLightCycleMgr::GetFloorPoint(HOBJECT hObj)
{
	LTVector vPos, vDims;
	g_pLTServer->GetObjectPos(hObj, &vPos);
	g_pPhysicsLT->GetObjectDims(hObj, &vDims);
	vPos.y -= vDims.y;
	return vPos;
}

CLightCycleMgr::Cyclist* CLightCycleMgr::FindCyclist(HOBJECT hObj) const
{
	if (!hObj) return NULL;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj)
		{
			return m_Cyclists[i];
		}
	}
	return NULL;
}

void CLightCycleMgr::SendAdd(const Cyclist* pCyclist, HCLIENT hClient)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_ADD_CYCLIST);
	cMsg.Writeuint16(pCyclist->nId);
	cMsg.WriteObject(pCyclist->hObject);
	cMsg.Writeuint8(pCyclist->nColorId);
	cMsg.Writebool(pCyclist->bCrashed);
	const CLightCycleTrail& trail = pCyclist->Trail;
	cMsg.Writeuint16((uint16)trail.GetNumPoints());
	for (uint32 i = 0; i < trail.GetNumPoints(); i++)
	{
		cMsg.WriteLTVector(trail.GetPoint(i));
	}
	cMsg.Writeuint32(pCyclist->nNameId);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void CLightCycleMgr::SendPoint(uint8 nSubMsg, const Cyclist* pCyclist, const LTVector& vPoint)
{
	// Before the add message, the add message carries the points and the crash.
	if (!pCyclist->bSent) return;

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(nSubMsg);
	cMsg.Writeuint16(pCyclist->nId);
	cMsg.WriteLTVector(vPoint);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

bool CLightCycleMgr::AddCyclist(HOBJECT hObj, ILightCycleRider* pRider, uint8 nColorId, const LTVector& vStart, bool bTestCrashes, uint32 nNameId)
{
	if (!hObj) return false;

	RemoveCyclist(hObj);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;

	Cyclist* pCyclist = debug_new(Cyclist);
	pCyclist->hObject = hObj;
	pCyclist->nId = m_nNextId++;
	pCyclist->pRider = pRider;
	pCyclist->nNameId = nNameId;
	pCyclist->nColorId = nColorId;
	pCyclist->bTestCrashes = bTestCrashes;
	pCyclist->bCrashed = false;
	pCyclist->vLastPoint = vStart;
	pCyclist->Trail.SetMaxLength(pType ? pType->fMaxTrailLength : 0.0f);
	pCyclist->Trail.Start(vStart);
	pCyclist->fSendTime = g_pLTServer->GetTime() + kAddDelay;
	pCyclist->bSent = false;
	m_Cyclists.push_back(pCyclist);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE add %s color=%s start=(%.0f %.0f %.0f)", ObjName(hObj).szName,
			pColor ? pColor->szName : "?", vStart.x, vStart.y, vStart.z);
	}

	return true;
}

void CLightCycleMgr::DeleteCyclist(uint32 i)
{
	Cyclist* pCyclist = m_Cyclists[i];
	m_Cyclists.erase(m_Cyclists.begin() + i);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_REMOVE_CYCLIST);
	cMsg.Writeuint16(pCyclist->nId);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);

	debug_delete(pCyclist);
}

bool CLightCycleMgr::RemoveCyclist(HOBJECT hObj)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj)
		{
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE remove %s", ObjName(hObj).szName);
			}
			DeleteCyclist(i);
			return true;
		}
	}
	return false;
}

void CLightCycleMgr::RestartTrail(HOBJECT hObj, const LTVector& vStart)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || pCyclist->bCrashed) return;

	pCyclist->Trail.Start(vStart);
	pCyclist->vLastPoint = vStart;
	if (pCyclist->bSent)
	{
		SendAdd(pCyclist, LTNULL);
	}
}

void CLightCycleMgr::AddCorner(HOBJECT hObj, const LTVector& vPoint)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || pCyclist->bCrashed) return;

	if (pCyclist->bTestCrashes)
	{
		LTVector vHit;
		if (TestMove(hObj, pCyclist->vLastPoint, vPoint, &vHit))
		{
			Crash(hObj, vHit);
			return;
		}
	}

	pCyclist->Trail.AddCorner(vPoint);
	pCyclist->vLastPoint = vPoint;
	SendPoint(LCI_TRAIL_CORNER, pCyclist, vPoint);
}

void CLightCycleMgr::Crash(HOBJECT hObj, const LTVector& vPoint)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || pCyclist->bCrashed) return;

	pCyclist->bCrashed = true;
	pCyclist->Trail.SetHead(vPoint);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(pCyclist->nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	pCyclist->Trail.StartDerez(g_pLTServer->GetTime(), 0.0f, pType ? pType->fDerezTime : 0.0f);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE crash %s at (%.0f %.0f %.0f) t=%.2f", ObjName(hObj).szName,
			vPoint.x, vPoint.y, vPoint.z, g_pLTServer->GetTime());
	}

	SendPoint(LCI_DEREZ_CYCLIST, pCyclist, vPoint);

	if (pCyclist->pRider)
	{
		pCyclist->pRider->OnLightCycleCrash(vPoint);
	}
}

bool CLightCycleMgr::TestMove(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit) const
{
	bool bHit = false;
	float fBest = 0.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;

		LTVector vHit;
		if (pOther->Trail.Sweep(vFrom, vTo, pOther->hObject == hObj, &vHit))
		{
			float fDist = vFrom.DistSqr(vHit);
			if (!bHit || fDist < fBest)
			{
				bHit = true;
				fBest = fDist;
				m_hLastHitOwner = pOther->hObject;
				if (pvHit) *pvHit = vHit;
			}
		}
	}
	LTVector vLooseHit;
	if (m_LooseWalls.Sweep(vFrom, vTo, &vLooseHit))
	{
		if (!bHit || vFrom.DistSqr(vLooseHit) < fBest)
		{
			bHit = true;
			m_hLastHitOwner = LTNULL;
			if (pvHit) *pvHit = vLooseHit;
		}
	}
	return bHit;
}

float CLightCycleMgr::GetWallDistance(HOBJECT hObj, const LTVector& vPoint) const
{
	float fBest = -1.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;

		float fDist = pOther->Trail.Distance(vPoint, pOther->hObject == hObj);
		if (fDist >= 0.0f && (fBest < 0.0f || fDist < fBest))
		{
			fBest = fDist;
		}
	}
	float fLoose = m_LooseWalls.Distance(vPoint);
	if (fLoose >= 0.0f && (fBest < 0.0f || fLoose < fBest)) fBest = fLoose;
	return fBest;
}

void CLightCycleMgr::Update()
{
	float fNow = g_pLTServer->GetTime();
	float fFrameTime = g_pLTServer->GetFrameTime();
	m_LooseWalls.Update(fNow, fFrameTime);
	UpdateMissiles(fNow, fFrameTime);

	for (uint32 i = 0; i < m_Cyclists.size(); )
	{
		Cyclist* pCyclist = m_Cyclists[i];
		if (!pCyclist->hObject)
		{
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE the object of a cyclist is gone");
			}
			DeleteCyclist(i);
			continue;
		}

		if (!pCyclist->bSent && g_pLTServer->GetTime() >= pCyclist->fSendTime)
		{
			pCyclist->bSent = true;
			SendAdd(pCyclist, LTNULL);
		}

		if (!pCyclist->bCrashed)
		{
			LTVector vPoint = GetFloorPoint(pCyclist->hObject);
			if (pCyclist->bTestCrashes)
			{
				LTVector vHit;
				if (TestMove(pCyclist->hObject, pCyclist->vLastPoint, vPoint, &vHit))
				{
					if (!pCyclist->pRider || !pCyclist->pRider->AbsorbTrailHit())
					{
						if (m_bDebug)
						{
							g_pLTServer->CPrint("LTCYCLE %s hits the trail of %s", ObjName(pCyclist->hObject).szName,
								m_hLastHitOwner ? ObjName(m_hLastHitOwner).szName : "?");
						}
						Crash(pCyclist->hObject, vHit);
						i++;
						continue;
					}
				}
			}
			pCyclist->Trail.SetHead(vPoint);
			pCyclist->vLastPoint = vPoint;
		}
		i++;
	}
}

void CLightCycleMgr::GetRidingObjects(std::vector<HOBJECT>& objects) const
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject && !m_Cyclists[i]->bCrashed)
		{
			objects.push_back(m_Cyclists[i]->hObject);
		}
	}
}

void CLightCycleMgr::SendAll(HCLIENT hClient)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->bSent)
		{
			SendAdd(m_Cyclists[i], hClient);
		}
	}
}

void CLightCycleMgr::HandleClientMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	HOBJECT hPlayer = LTNULL;
	CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hSender);
	if (pPlayer)
	{
		hPlayer = pPlayer->m_hObject;
	}

	uint8 nSubMsg = pMsg->Readuint8();
	Cyclist* pCyclist = FindCyclist(hPlayer);
	if (!pCyclist)
	{
		if (m_bDebug)
		{
			g_pLTServer->CPrint("LTCYCLE client message %d for a player that is not on a cycle: ignored", nSubMsg);
		}
		return;
	}

	switch (nSubMsg)
	{
		case LCI_TRAIL_START:
			RestartTrail(hPlayer, pMsg->ReadLTVector());
			break;

		case LCI_TRAIL_CORNER:
			AddCorner(hPlayer, pMsg->ReadLTVector());
			break;

		case LCI_CRASH:
			Crash(hPlayer, pMsg->ReadLTVector());
			break;

		case LCI_POWERUP_USE:
		{
			uint8 nType = pMsg->Readuint8();
			LTVector vPoint = pMsg->ReadLTVector();
			LTVector vDir = pMsg->ReadLTVector();
			if (nType == kLCPowerup_Missile) FireMissile(hPlayer, vPoint, vDir);
			else if (nType == kLCPowerup_TrailSpike) UseTrailSpike(hPlayer, vPoint, vDir);
			else g_pLTServer->CPrint("LightCycleMgr: the client uses the powerup %d, which the server does not do", (int)nType);
		}
		break;

		case LCI_RACE_REPLY:
			if (pCyclist->pRider)
			{
				pCyclist->pRider->OnLightCycleRaceReply(pMsg->Readbool());
			}
			break;

		default:
			g_pLTServer->CPrint("LightCycleMgr: unknown client message %d", nSubMsg);
			break;
	}
}

void CLightCycleMgr::FireMissile(HOBJECT hOwner, const LTVector& vFloorPoint, const LTVector& vDir)
{
	Missile missile;
	missile.nId = m_nNextMissileId++;
	missile.hOwner = hOwner;
	missile.vPos = vFloorPoint;
	missile.vDir = LTVector(vDir.x, 0.0f, vDir.z);
	if (missile.vDir.MagSqr() < 0.01f) return;
	missile.vDir.Normalize();
	missile.fEndTime = g_pLTServer->GetTime() + kMissileLifeTime;
	m_Missiles.push_back(missile);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_MISSILE_FIRE);
	cMsg.Writeuint16(missile.nId);
	cMsg.WriteLTVector(missile.vPos);
	cMsg.WriteLTVector(missile.vDir);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE %s fires missile %d at (%.0f %.0f)", ObjName(hOwner).szName, (int)missile.nId, vFloorPoint.x, vFloorPoint.z);
	}
}

void CLightCycleMgr::UseTrailSpike(HOBJECT hOwner, const LTVector& vFloorPoint, const LTVector& vDir)
{
	Cyclist* pOwner = FindCyclist(hOwner);
	if (!pOwner) return;

	LTVector vRight(vDir.z, 0.0f, -vDir.x);
	if (vRight.MagSqr() < 0.01f) return;
	vRight.Normalize();
	float fDist = CLightCycleButeMgr::Instance()->GetGlobals().fTrailSpikeDist;

	// The spike starts behind the cycle: the next move of the cycle must not cross it.
	LTVector vBack(vDir.x, 0.0f, vDir.z);
	vBack.Normalize();
	LTVector vFrom = vFloorPoint - vBack * kSpikeBehind;

	for (int nSide = -1; nSide <= 1; nSide += 2)
	{
		LTVector vTo = vFrom + vRight * (fDist * (float)nSide);
		m_LooseWalls.AddSpike(pOwner->nColorId, vFrom, vTo);

		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
		cMsg.Writeuint8(LCI_WALL_SPIKE);
		cMsg.Writeuint8(pOwner->nColorId);
		cMsg.WriteLTVector(vFrom);
		cMsg.WriteLTVector(vTo);
		g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	}

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE %s uses a trail spike at (%.0f %.0f)", ObjName(hOwner).szName, vFloorPoint.x, vFloorPoint.z);
	}
}

void CLightCycleMgr::SeverTrail(Cyclist* pCyclist, const LTVector& vPoint)
{
	std::vector<LTVector> cut;
	if (!pCyclist->Trail.SeverAt(vPoint, cut)) return;
	m_LooseWalls.AddSevered(pCyclist->nColorId, cut, g_pLTServer->GetTime());
	SendPoint(LCI_TRAIL_SEVER, pCyclist, vPoint);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE missile severs the trail of %s at (%.0f %.0f)", ObjName(pCyclist->hObject).szName, vPoint.x, vPoint.z);
	}
}

void CLightCycleMgr::EndMissile(uint32 i, const LTVector& vPoint)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_MISSILE_END);
	cMsg.Writeuint16(m_Missiles[i].nId);
	cMsg.WriteLTVector(vPoint);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	m_Missiles.erase(m_Missiles.begin() + i);
}

void CLightCycleMgr::UpdateMissiles(float fNow, float fFrameTime)
{
	float fSpeed = CLightCycleButeMgr::Instance()->GetGlobals().fMissileSpeed;
	for (uint32 i = 0; i < m_Missiles.size(); )
	{
		Missile& missile = m_Missiles[i];
		LTVector vFrom = missile.vPos;
		LTVector vTo = vFrom + missile.vDir * (fSpeed * fFrameTime);

		IntersectQuery IQuery;
		IntersectInfo IInfo;
		IQuery.m_From = vFrom + LTVector(0.0f, kMissileHeight, 0.0f);
		IQuery.m_To = vTo + LTVector(0.0f, kMissileHeight, 0.0f);
		IQuery.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
		bool bWorld = g_pLTServer->IntersectSegment(&IQuery, &IInfo) != LTFALSE;
		if (bWorld)
		{
			vTo = LTVector(IInfo.m_Point.x, vFrom.y, IInfo.m_Point.z);
		}

		Cyclist* pVictim = NULL;
		for (uint32 c = 0; c < m_Cyclists.size() && !pVictim; c++)
		{
			Cyclist* pCyclist = m_Cyclists[c];
			if (pCyclist->bCrashed || pCyclist->hObject == missile.hOwner || !pCyclist->hObject) continue;
			LTVector vCycle = GetFloorPoint(pCyclist->hObject);
			if (fabsf(vCycle.y - vFrom.y) > LIGHTCYCLE_WALL_LEVEL_DIFF) continue;
			if (DistanceXZ(vCycle, vFrom, vTo) < kMissileHitRadius) pVictim = pCyclist;
		}
		if (pVictim)
		{
			LTVector vHit = GetFloorPoint(pVictim->hObject);
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE missile %d hits the cycle of %s", (int)missile.nId, ObjName(pVictim->hObject).szName);
			}
			EndMissile(i, vHit);
			Crash(pVictim->hObject, vHit);
			continue;
		}

		for (uint32 c = 0; c < m_Cyclists.size(); c++)
		{
			Cyclist* pCyclist = m_Cyclists[c];
			if (pCyclist->Trail.IsDerezzing()) continue;
			LTVector vHit;
			if (pCyclist->Trail.Sweep(vFrom, vTo, pCyclist->hObject == missile.hOwner, &vHit))
			{
				SeverTrail(pCyclist, vHit);
			}
		}

		if (bWorld || fNow >= missile.fEndTime)
		{
			EndMissile(i, vTo);
			continue;
		}
		missile.vPos = vTo;
		i++;
	}
}
