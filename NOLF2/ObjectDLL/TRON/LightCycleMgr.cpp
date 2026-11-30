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

bool CLightCycleMgr::AddCyclist(HOBJECT hObj, ILightCycleRider* pRider, uint8 nColorId, const LTVector& vStart, bool bTestCrashes)
{
	if (!hObj) return false;

	RemoveCyclist(hObj);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;

	Cyclist* pCyclist = debug_new(Cyclist);
	pCyclist->hObject = hObj;
	pCyclist->nId = m_nNextId++;
	pCyclist->pRider = pRider;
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
	return fBest;
}

void CLightCycleMgr::Update()
{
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
