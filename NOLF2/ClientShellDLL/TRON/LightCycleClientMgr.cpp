// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleClientMgr.cpp
//
// PURPOSE : Client light cycle manager
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "LightCycleClientMgr.h"
#include "LightCycleShared.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "ClientFXMgr.h"
#include "MsgIDs.h"
#include "RetailStrings.h"
#include "ClientUtilities.h"
#include <stdlib.h>

namespace
{
	// The retail strings of the question after a crash (CRES.DLL).
	const int kRetryStringId		= 918;	// "Retry light cycles?"
	const int kEndOfLineStringId	= 1011;	// "END OF LINE."

	// Time from the crash to the question. Retail shows the derez first; the delay is not taken from retail.
	const float kRetryDelay = 2.0f;

	// A move this much shorter than the wanted move is a crash into the world.
	const float kWallCrashRatio = 0.5f;

	// A jump of the player larger than this is a teleport: the trail starts again.
	const float kTeleportDist = 512.0f;

	const float kTopEdgeHeight = 4.0f;

	// Chase camera on the cycle. These values are not taken from retail.
	const char* const kChaseVars[3] = { "ChaseCamDistBack", "ChaseCamDistUp", "ChaseCamOffset" };
	const float kChaseValues[3] = { 260.0f, 60.0f, 30.0f };
	float s_fSavedChase[3] = { 100.0f, 10.0f, 50.0f };
	bool s_bChaseSaved = false;

	float Approach(float fValue, float fTarget, float fUpRate, float fDownRate, float fFrameTime)
	{
		if (fValue < fTarget) return LTMIN(fTarget, fValue + fUpRate * fFrameTime);
		if (fValue > fTarget) return LTMAX(fTarget, fValue - fDownRate * fFrameTime);
		return fValue;
	}

	void SetVert(LT_VERTG& v, const LTVector& vPos, uint8 r, uint8 g, uint8 b, uint8 a)
	{
		v.x = vPos.x;
		v.y = vPos.y;
		v.z = vPos.z;
		v.rgba.r = r;
		v.rgba.g = g;
		v.rgba.b = b;
		v.rgba.a = a;
	}
}

CLightCycleClientMgr& CLightCycleClientMgr::Instance()
{
	static CLightCycleClientMgr s_Mgr;
	return s_Mgr;
}

CLightCycleClientMgr::CLightCycleClientMgr()
{
	m_hCanvas = LTNULL;
	m_bLocalOn = false;
	m_bLocalTrailStarted = false;
	m_bLocalCrashed = false;
	m_nLocalColorId = 0;
	memset(&m_Speeds, 0, sizeof(m_Speeds));
	m_fSpeed = 0.0f;
	m_fManualAdd = 0.0f;
	m_fWallAdd = 0.0f;
	m_fBrakeSub = 0.0f;
	m_vLastFloorPoint.Init();
	m_hLocalModel = LTNULL;
	m_fRetryTime = -1.0f;
	m_bRaceSkip = false;
	m_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;
}

CLightCycleClientMgr::~CLightCycleClientMgr()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		debug_delete(m_Cyclists[i]);
	}
	m_Cyclists.clear();
}

CLightCycleClientMgr::Cyclist* CLightCycleClientMgr::FindCyclist(HOBJECT hObj)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj) return m_Cyclists[i];
	}
	return NULL;
}

void CLightCycleClientMgr::RemoveCyclist(HOBJECT hObj)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj)
		{
			if (m_Cyclists[i]->bLocal)
			{
				m_bLocalTrailStarted = false;
			}
			debug_delete(m_Cyclists[i]);
			m_Cyclists.erase(m_Cyclists.begin() + i);
			return;
		}
	}
}

void CLightCycleClientMgr::ClearCyclists()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		debug_delete(m_Cyclists[i]);
	}
	m_Cyclists.clear();
	m_bLocalTrailStarted = false;
}

void CLightCycleClientMgr::OnEnterWorld()
{
	ClearCyclists();
	m_bLocalOn = false;
	m_bLocalCrashed = false;
	m_hCanvas = LTNULL;
	m_hLocalModel = LTNULL;
	m_fRetryTime = -1.0f;
}

void CLightCycleClientMgr::OnExitWorld()
{
	ClearCyclists();
	if (m_hCanvas)
	{
		g_pLTClient->RemoveObject(m_hCanvas);
		m_hCanvas = LTNULL;
	}
	RemoveLocalModel();
	m_fRetryTime = -1.0f;
}

void CLightCycleClientMgr::OnMessage(ILTMessage_Read* pMsg)
{
	uint8 nSubMsg = pMsg->Readuint8();
	switch (nSubMsg)
	{
		case LCI_ADD_CYCLIST:		HandleAdd(pMsg);	break;
		case LCI_TRAIL_CORNER:		HandleCorner(pMsg);	break;
		case LCI_DEREZ_CYCLIST:		HandleDerez(pMsg);	break;

		case LCI_REMOVE_CYCLIST:
		{
			HOBJECT hObj = pMsg->ReadObject();
			if (hObj && hObj == g_pLTClient->GetClientObject())
			{
				RemoveLocalModel();
				m_fRetryTime = -1.0f;
			}
			RemoveCyclist(hObj);
		}
		break;

		case LCI_RACE_SKIP:
			m_bRaceSkip = pMsg->Readbool();
			break;

		default:
			g_pLTClient->CPrint("LightCycleClientMgr: unknown message %d", nSubMsg);
			break;
	}
}

void CLightCycleClientMgr::HandleAdd(ILTMessage_Read* pMsg)
{
	HOBJECT hObj = pMsg->ReadObject();
	uint8 nColorId = pMsg->Readuint8();
	bool bCrashed = pMsg->Readbool();
	uint16 nPoints = pMsg->Readuint16();

	if (!hObj)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: a cyclist object is not on the client. Its trail is not shown.");
		return;
	}

	Cyclist* pCyclist = FindCyclist(hObj);
	if (pCyclist && pCyclist->bLocal && m_bLocalTrailStarted)
	{
		// The server answers the start of the local trail. The local trail stays as it is.
		for (uint16 i = 0; i < nPoints; i++) pMsg->ReadLTVector();
		return;
	}
	if (!pCyclist)
	{
		pCyclist = debug_new(Cyclist);
		pCyclist->hObject = hObj;
		m_Cyclists.push_back(pCyclist);
	}
	pCyclist->nColorId = nColorId;
	pCyclist->bCrashed = bCrashed;
	pCyclist->bLocal = (hObj == g_pLTClient->GetClientObject());
	pCyclist->Trail.Reset();

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	pCyclist->Trail.SetMaxLength(pType ? pType->fMaxTrailLength : 0.0f);

	for (uint16 i = 0; i < nPoints; i++)
	{
		pCyclist->Trail.AddCorner(pMsg->ReadLTVector());
	}

	if (pCyclist->bLocal)
	{
		// The client makes the trail of its own cycle. StartLocalTrail sends the start point to the server.
		pCyclist->Trail.Reset();
		m_nLocalColorId = nColorId;
		m_bLocalTrailStarted = false;
		m_bLocalCrashed = bCrashed;
		if (!pColor || !CLightCycleButeMgr::Instance()->GetSpeeds(pColor, m_Speeds))
		{
			memset(&m_Speeds, 0, sizeof(m_Speeds));
		}
		m_fSpeed = m_Speeds.fBaseSpeed;
		m_fManualAdd = m_fWallAdd = m_fBrakeSub = 0.0f;
		CreateLocalModel(pColor);
	}

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE client add color=%s local=%d points=%d", pColor ? pColor->szName : "?",
			(int)pCyclist->bLocal, (int)nPoints);
	}
}

void CLightCycleClientMgr::HandleCorner(ILTMessage_Read* pMsg)
{
	HOBJECT hObj = pMsg->ReadObject();
	LTVector vPoint = pMsg->ReadLTVector();
	Cyclist* pCyclist = FindCyclist(hObj);
	if (pCyclist && !pCyclist->bLocal)
	{
		pCyclist->Trail.AddCorner(vPoint);
	}
}

void CLightCycleClientMgr::HandleDerez(ILTMessage_Read* pMsg)
{
	HOBJECT hObj = pMsg->ReadObject();
	LTVector vPoint = pMsg->ReadLTVector();
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist) return;

	pCyclist->bCrashed = true;
	pCyclist->Trail.SetHead(vPoint);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(pCyclist->nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	pCyclist->Trail.StartDerez(g_pLTClient->GetTime(), 0.0f, pType ? pType->fDerezTime : 0.0f);

	if (pColor && pColor->nNumDeathFX > 0)
	{
		LTRotation rRot;
		g_pLTClient->GetObjectRotation(pCyclist->bLocal && m_hLocalModel ? m_hLocalModel : hObj, &rRot);
		CLIENTFX_CREATESTRUCT fxInit(pColor->szDeathFX[0], 0, vPoint, rRot);
		g_pClientFXMgr->CreateClientFX(LTNULL, fxInit, LTTRUE);
	}

	if (pCyclist->bLocal)
	{
		m_bLocalCrashed = true;
		m_fSpeed = 0.0f;
		RemoveLocalModel();
		m_fRetryTime = g_pLTClient->GetTime() + kRetryDelay;
	}
}

LTVector CLightCycleClientMgr::GetLocalFloorPoint() const
{
	LTVector vPos(0, 0, 0), vDims(0, 0, 0);
	HOBJECT hObj = g_pPlayerMgr->GetMoveMgr()->GetObject();
	if (hObj)
	{
		g_pLTClient->GetObjectPos(hObj, &vPos);
		g_pPhysicsLT->GetObjectDims(hObj, &vDims);
	}
	vPos.y -= vDims.y;
	return vPos;
}

void CLightCycleClientMgr::SendPoint(uint8 nSubMsg, const LTVector& vPoint)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(nSubMsg);
	cMsg.WriteLTVector(vPoint);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

void CLightCycleClientMgr::StartLocalTrail()
{
	Cyclist* pCyclist = FindCyclist(g_pLTClient->GetClientObject());
	if (!pCyclist) return;

	LTVector vStart = GetLocalFloorPoint();
	pCyclist->Trail.Start(vStart);
	m_vLastFloorPoint = vStart;
	m_bLocalTrailStarted = true;
	SendPoint(LCI_TRAIL_START, vStart);

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE local trail start (%.0f %.0f %.0f) speed=%.0f", vStart.x, vStart.y, vStart.z, m_fSpeed);
	}
}

void CLightCycleClientMgr::OnLocalCycleOn(bool bOn)
{
	if (m_bLocalOn == bOn) return;
	m_bLocalOn = bOn;

	if (bOn)
	{
		m_bLocalCrashed = false;
		for (int i = 0; i < 3; i++)
		{
			if (!s_bChaseSaved)
			{
				s_fSavedChase[i] = GetConsoleFloat(kChaseVars[i], s_fSavedChase[i]);
			}
			WriteConsoleFloat(kChaseVars[i], kChaseValues[i]);
		}
		s_bChaseSaved = true;
		g_pPlayerMgr->SetExternalCamera(LTTRUE);
	}
	else
	{
		g_pPlayerMgr->SetExternalCamera(LTFALSE);
		if (s_bChaseSaved)
		{
			for (int i = 0; i < 3; i++)
			{
				WriteConsoleFloat(kChaseVars[i], s_fSavedChase[i]);
			}
			s_bChaseSaved = false;
		}
		RemoveLocalModel();
		m_fRetryTime = -1.0f;
	}
}

void CLightCycleClientMgr::UpdateLocalSpeed(float fFrameTime, bool bAccel, bool bBrake)
{
	if (m_bLocalCrashed || !m_bLocalTrailStarted)
	{
		m_fSpeed = m_bLocalCrashed ? 0.0f : m_Speeds.fBaseSpeed;
		return;
	}

	// LightCycles.txt: manual accel, wall accel and brake add together on the base speed.
	m_fManualAdd = Approach(m_fManualAdd, bAccel ? m_Speeds.fMaxManualSpeedAdd : 0.0f,
		m_Speeds.fNormalAccelRate, m_Speeds.fNormalDecelRate, fFrameTime);
	m_fBrakeSub = Approach(m_fBrakeSub, bBrake ? (m_Speeds.fBaseSpeed - m_Speeds.fMinSpeed) : 0.0f,
		m_Speeds.fBrakeDecelRate, m_Speeds.fNormalAccelRate, fFrameTime);

	bool bNearWall = false;
	LTVector vPoint = GetLocalFloorPoint();
	for (uint32 i = 0; i < m_Cyclists.size() && !bNearWall; i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		float fDist = pOther->Trail.Distance(vPoint, pOther->bLocal);
		bNearWall = (fDist >= 0.0f && fDist <= m_Speeds.fMaxWallDist);
	}
	m_fWallAdd = Approach(m_fWallAdd, bNearWall ? m_Speeds.fMaxExternalSpeedAdd : 0.0f,
		m_Speeds.fMaxWallAccelRate, m_Speeds.fNormalDecelRate, fFrameTime);

	m_fSpeed = LTMAX(m_Speeds.fMinSpeed, m_Speeds.fBaseSpeed + m_fManualAdd + m_fWallAdd - m_fBrakeSub);
}

void CLightCycleClientMgr::OnLocalTurn(const LTVector& vFloorPoint)
{
	Cyclist* pCyclist = FindCyclist(g_pLTClient->GetClientObject());
	if (!pCyclist || !m_bLocalTrailStarted || m_bLocalCrashed) return;

	pCyclist->Trail.AddCorner(vFloorPoint);
	SendPoint(LCI_TRAIL_CORNER, vFloorPoint);

	// The turn costs a part of the speed above the base speed.
	float fKeep = 1.0f - m_Speeds.fTurnSpeedLossPercent;
	m_fManualAdd *= fKeep;
	m_fWallAdd *= fKeep;
}

bool CLightCycleClientMgr::OnLocalMove(const LTVector& vFrom, const LTVector& vTo, const LTVector& vWanted)
{
	if (!m_bLocalTrailStarted || m_bLocalCrashed) return false;

	LTVector vDims(0, 0, 0);
	g_pPhysicsLT->GetObjectDims(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vDims);
	LTVector vFloorFrom(vFrom.x, vFrom.y - vDims.y, vFrom.z);
	LTVector vFloorTo(vTo.x, vTo.y - vDims.y, vTo.z);

	LTVector vHit;
	bool bHit = false;
	float fBest = 0.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		LTVector vTrailHit;
		if (pOther->Trail.Sweep(vFloorFrom, vFloorTo, pOther->bLocal, &vTrailHit))
		{
			float fDist = vFloorFrom.DistSqr(vTrailHit);
			if (!bHit || fDist < fBest)
			{
				bHit = true;
				fBest = fDist;
				vHit = vTrailHit;
			}
		}
	}

	if (!bHit)
	{
		float fWanted = sqrtf((vWanted.x - vFrom.x) * (vWanted.x - vFrom.x) + (vWanted.z - vFrom.z) * (vWanted.z - vFrom.z));
		float fMoved = sqrtf((vTo.x - vFrom.x) * (vTo.x - vFrom.x) + (vTo.z - vFrom.z) * (vTo.z - vFrom.z));
		if (fWanted > 1.0f && fMoved < fWanted * kWallCrashRatio)
		{
			bHit = true;
			vHit = vFloorTo;
		}
	}

	if (bHit)
	{
		LocalCrash(vHit);
		return true;
	}

	m_vLastFloorPoint = vFloorTo;
	return false;
}

void CLightCycleClientMgr::OnLocalMoved()
{
	Cyclist* pCyclist = FindCyclist(g_pLTClient->GetClientObject());
	if (pCyclist && !pCyclist->bCrashed && m_bLocalTrailStarted)
	{
		pCyclist->Trail.SetHead(GetLocalFloorPoint());
	}
	UpdateLocalModel();
}

void CLightCycleClientMgr::LocalCrash(const LTVector& vPoint)
{
	m_bLocalCrashed = true;
	m_fSpeed = 0.0f;
	SendPoint(LCI_CRASH, vPoint);

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE local crash at (%.0f %.0f %.0f) t=%.2f", vPoint.x, vPoint.y, vPoint.z, g_pLTClient->GetTime());
	}
}

void CLightCycleClientMgr::CreateLocalModel(const LIGHTCYCLE_COLOR* pColor)
{
	RemoveLocalModel();
	if (!pColor) return;

	ObjectCreateStruct createStruct;
	INIT_OBJECTCREATESTRUCT(createStruct);
	createStruct.m_ObjectType = OT_MODEL;
	createStruct.m_Flags = FLAG_VISIBLE;
	createStruct.m_Flags2 = FLAG2_DYNAMICDIRLIGHT;
	createStruct.m_Pos = GetLocalFloorPoint();
	SAFE_STRCPY(createStruct.m_Filename, pColor->szModelFile);
	for (uint8 i = 0; i < pColor->nNumSkins && i < MAX_MODEL_TEXTURES; i++)
	{
		SAFE_STRCPY(createStruct.m_SkinNames[i], pColor->szSkins[i]);
	}
	for (uint8 i = 0; i < pColor->nNumRenderStyles && i < MAX_MODEL_RENDERSTYLES; i++)
	{
		SAFE_STRCPY(createStruct.m_RenderStyleNames[i], pColor->szRenderStyles[i]);
	}

	m_hLocalModel = g_pLTClient->CreateObject(&createStruct);
	if (!m_hLocalModel)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: cannot create the cycle model %s", pColor->szModelFile);
		return;
	}
	UpdateLocalModel();

	// The super cycle is open: RiderFX shows the rider on it.
	if (pColor->szRiderFX[0])
	{
		CLIENTFX_CREATESTRUCT fxInit(pColor->szRiderFX, FXFLAG_LOOP, m_hLocalModel);
		g_pClientFXMgr->CreateClientFX(&m_RiderFX, fxInit, LTTRUE);
		if (!m_RiderFX.IsValid())
		{
			g_pLTClient->CPrint("LightCycleClientMgr: cannot create the rider FX %s", pColor->szRiderFX);
		}
	}
}

void CLightCycleClientMgr::RemoveLocalModel()
{
	if (m_RiderFX.IsValid())
	{
		g_pClientFXMgr->ShutdownClientFX(&m_RiderFX);
	}
	if (m_hLocalModel)
	{
		g_pLTClient->RemoveObject(m_hLocalModel);
		m_hLocalModel = LTNULL;
	}
}

void CLightCycleClientMgr::UpdateLocalModel()
{
	if (!m_hLocalModel) return;

	LTRotation rRot(0.0f, g_pPlayerMgr->GetPlayerYaw(), 0.0f);
	LTVector vPos = GetLocalFloorPoint();
	g_pLTClient->SetObjectPosAndRotation(m_hLocalModel, &vPos, &rRot);
}

void CLightCycleClientMgr::Update()
{
	// A load restores the cycle physics without a change of the physics model, and resets the camera.
	bool bCyclePhysics = g_pPlayerMgr->GetMoveMgr()->GetVehicleMgr()->GetPhysicsModel() == PPM_LIGHTCYCLE;
	if (bCyclePhysics && (!m_bLocalOn || g_pPlayerMgr->IsFirstPerson()))
	{
		m_bLocalOn = false;
		OnLocalCycleOn(true);
	}

	if (m_bLocalOn && !m_bLocalTrailStarted && FindCyclist(g_pLTClient->GetClientObject()))
	{
		StartLocalTrail();
	}

	if (m_bLocalOn && m_bLocalTrailStarted && !m_bLocalCrashed)
	{
		LTVector vPoint = GetLocalFloorPoint();
		if (vPoint.Dist(m_vLastFloorPoint) > kTeleportDist)
		{
			StartLocalTrail();
		}
	}

	float fNow = g_pLTClient->GetTime();
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		Cyclist* pCyclist = m_Cyclists[i];
		if (pCyclist->bCrashed || pCyclist->Trail.IsEmpty()) continue;

		if (pCyclist->bLocal)
		{
			continue;
		}
		else if (pCyclist->hObject)
		{
			LTVector vPos, vDims;
			g_pLTClient->GetObjectPos(pCyclist->hObject, &vPos);
			g_pPhysicsLT->GetObjectDims(pCyclist->hObject, &vDims);
			vPos.y -= vDims.y;
			pCyclist->Trail.SetHead(vPos);
		}
	}

	if (m_fRetryTime >= 0.0f && fNow >= m_fRetryTime)
	{
		m_fRetryTime = -1.0f;
		ShowRetryQuestion();
	}

	if (!m_Cyclists.empty() && !m_hCanvas)
	{
		CreateCanvas();
	}
	if (m_hCanvas)
	{
		LTVector vCamPos;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &vCamPos);
		g_pLTClient->SetObjectPos(m_hCanvas, &vCamPos);
	}
}

void CLightCycleClientMgr::ShowRetryQuestion()
{
	char szText[256];
	if (!LoadRetailString(kRetryStringId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the retail string %d is missing", kRetryStringId);
		SAFE_STRCPY(szText, "Retry light cycles?");
	}

	MBCreate mb;
	mb.eType = LTMB_YESNO;
	mb.pFn = OnRetryAnswer;
	mb.pData = this;
	g_pInterfaceMgr->ShowMessageBox(szText, &mb, 0, LTTRUE);
}

void CLightCycleClientMgr::OnRetryAnswer(LTBOOL bReturn, void* pData)
{
	CLightCycleClientMgr* pMgr = (CLightCycleClientMgr*)pData;
	if (bReturn || pMgr->m_bRaceSkip)
	{
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
		cMsg.Writeuint8(LCI_RACE_REPLY);
		cMsg.Writebool(bReturn ? true : false);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
		return;
	}

	// Retail: without a RACETRIGGERNO target, "no" ends the game with "END OF LINE.".
	char szText[256];
	if (!LoadRetailString(kEndOfLineStringId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the retail string %d is missing", kEndOfLineStringId);
		SAFE_STRCPY(szText, "END OF LINE.");
	}
	MBCreate mb;
	mb.eType = LTMB_OK;
	mb.pFn = OnEndOfLine;
	mb.pData = pMgr;
	g_pInterfaceMgr->ShowMessageBox(szText, &mb, 0, LTTRUE);
}

void CLightCycleClientMgr::OnEndOfLine(LTBOOL /*bReturn*/, void* /*pData*/)
{
	g_pInterfaceMgr->MissionFailed(kEndOfLineStringId);
}

void CLightCycleClientMgr::CreateCanvas()
{
	ObjectCreateStruct createStruct;
	INIT_OBJECTCREATESTRUCT(createStruct);
	createStruct.m_ObjectType = OT_CANVAS;
	createStruct.m_Flags = FLAG_VISIBLE | FLAG_FOGDISABLE;
	g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &createStruct.m_Pos);

	m_hCanvas = g_pLTClient->CreateObject(&createStruct);
	if (!m_hCanvas)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: cannot create the trail canvas. The trails are not drawn.");
		return;
	}
	g_pLTClient->SetCanvasFn(m_hCanvas, DrawCanvas, this);
	g_pLTClient->SetCanvasRadius(m_hCanvas, 1000000.0f);
}

void CLightCycleClientMgr::DrawCanvas(HLOCALOBJ /*hObj*/, void* pUser)
{
	((CLightCycleClientMgr*)pUser)->Draw(g_pLTClient->GetDrawPrim());
}

void CLightCycleClientMgr::Draw(ILTDrawPrim* pDraw)
{
	HLOCALOBJ hCamera = g_pPlayerMgr->GetCamera();
	if (!pDraw || !hCamera) return;

	pDraw->SetCamera(hCamera);
	pDraw->SetTransformType(DRAWPRIM_TRANSFORM_WORLD);
	pDraw->SetTexture(LTNULL);
	pDraw->SetColorOp(DRAWPRIM_NOCOLOROP);
	pDraw->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
	pDraw->SetZBufferMode(DRAWPRIM_ZRO);
	pDraw->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	pDraw->SetCullMode(DRAWPRIM_CULL_NONE);
	pDraw->SetFogEnable(false);

	float fNow = g_pLTClient->GetTime();
	for (uint32 c = 0; c < m_Cyclists.size(); c++)
	{
		const Cyclist* pCyclist = m_Cyclists[c];
		const CLightCycleTrail& trail = pCyclist->Trail;
		if (trail.IsEmpty() || trail.IsGone(fNow)) continue;

		const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(pCyclist->nColorId);
		uint8 r = pColor ? pColor->nRed : 255, g = pColor ? pColor->nGreen : 255, b = pColor ? pColor->nBlue : 255;
		float fHeight = LIGHTCYCLE_WALL_HEIGHT * trail.GetHeightScale(fNow);
		LTVector vUp(0.0f, fHeight, 0.0f);
		LTVector vEdge(0.0f, LTMIN(kTopEdgeHeight, fHeight), 0.0f);

		uint32 nPoints = trail.GetNumPoints();
		for (uint32 i = 0; i < nPoints; i++)
		{
			const LTVector& vA = trail.GetPoint(i);
			const LTVector& vB = (i + 1 < nPoints) ? trail.GetPoint(i + 1) : trail.GetHead();
			if (i + 1 >= nPoints && !trail.HasHead()) break;

			LT_POLYG4 wall;
			SetVert(wall.verts[0], vA, r, g, b, 200);
			SetVert(wall.verts[1], vB, r, g, b, 200);
			SetVert(wall.verts[2], vB + vUp, r, g, b, 110);
			SetVert(wall.verts[3], vA + vUp, r, g, b, 110);
			pDraw->DrawPrim(&wall, 1);

			LT_POLYG4 edge;
			uint8 er = (uint8)LTMIN(255, r + 100), eg = (uint8)LTMIN(255, g + 100), eb = (uint8)LTMIN(255, b + 100);
			SetVert(edge.verts[0], vA + vUp - vEdge, er, eg, eb, 255);
			SetVert(edge.verts[1], vB + vUp - vEdge, er, eg, eb, 255);
			SetVert(edge.verts[2], vB + vUp, er, eg, eb, 255);
			SetVert(edge.verts[3], vA + vUp, er, eg, eb, 255);
			pDraw->DrawPrim(&edge, 1);
		}
	}
}
