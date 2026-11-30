#include "StdAfx.h"
#include "AILightCycle.h"
#include "LightCycleShared.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "ServerUtilities.h"
#include "GameServerShell.h"
#include "PlayerObj.h"
#include "CharacterMgr.h"
#include "ServerSoundMgr.h"
#include <stdlib.h>

BEGIN_CLASS(AILightCycle)
	ADD_STRINGPROP(CycleColor, "LightCycleRed")
	ADD_BOOLPROP(Scripted, LTFALSE)
	ADD_BOOLPROP(StartPaused, LTFALSE)
	ADD_STRINGPROP(Behavior, "wander")
	ADD_STRINGPROP(CrashCmd, "")
	ADD_STRINGPROP(RemoveCmd, "")
	ADD_STRINGPROP(RezInFXDoneCommand, "")
	ADD_LONGINTPROP(NameId, 0)
	ADD_BOOLPROP(GoForward, LTFALSE)
END_CLASS_DEFAULT_FLAGS(AILightCycle, GameBase, NULL, NULL, 0)

CMDMGR_BEGIN_REGISTER_CLASS( AILightCycle )
	CMDMGR_ADD_MSG( START,	1,	NULL,	"START" )
	CMDMGR_ADD_MSG( PAUSE,	1,	NULL,	"PAUSE" )
	CMDMGR_ADD_MSG( RESUME,	1,	NULL,	"RESUME" )
CMDMGR_END_REGISTER_CLASS( AILightCycle, GameBase )

namespace
{
	// The object position is the floor point under the cycle: the model has its origin on the floor.
	const LTVector kDims(24.0f, 1.0f, 60.0f);

	// Height above the floor of the rays that look for the world walls.
	const float kSensorHeight = 24.0f;

	// A turn needs this much free road on the new side.
	const float kMinTurnRoom = 300.0f;

	const float kMinTimeBetweenTurns = 0.25f;
	const float kRemoveDelay = 3.0f;
	const float kRezInDuration = 1.0f;

	const float kAggressiveLead = 800.0f;

	bool s_bDebug = false;
}

AILightCycle::AILightCycle() : GameBase(OT_MODEL)
{
	m_nColorId = 0;
	m_bColorValid = false;
	memset(&m_Speeds, 0, sizeof(m_Speeds));
	m_pType = NULL;
	m_eBehavior = kBehavior_Wander;
	m_bGoForward = false;
	m_nNameId = 0;
	m_bStartPaused = false;
	m_bRunning = false;
	m_bPaused = false;
	m_bCrashed = false;
	m_nHeading = 0;
	m_fLastTurnTime = 0.0f;
	m_fNextWanderTurn = 0.0f;
	m_fRemoveTime = -1.0f;
	m_fRezInDoneTime = -1.0f;
	m_bShield = false;
}

AILightCycle::~AILightCycle()
{
	if (g_pLightCycleMgr && m_hObject)
	{
		g_pLightCycleMgr->RemoveCyclist(m_hObject);
	}
}

uint32 AILightCycle::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
			{
				ReadProp((ObjectCreateStruct*)pData);
			}
			break;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			if (fData != INITIALUPDATE_SAVEGAME)
			{
				InitialUpdate();
			}
			return dwRet;
		}

		case MID_UPDATE:
		{
			Update();
			break;
		}

		case MID_SAVEOBJECT:
		{
			Save((ILTMessage_Write*)pData);
			break;
		}

		case MID_LOADOBJECT:
		{
			Load((ILTMessage_Read*)pData);
			break;
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void AILightCycle::ReadProp(ObjectCreateStruct *pStruct)
{
	s_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;

	GenericProp genProp;
	std::string sColor = "LightCycleRed";
	if (g_pLTServer->GetPropGeneric("CycleColor", &genProp) == LT_OK && genProp.m_String[0]) sColor = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("CrashCmd", &genProp) == LT_OK) m_sCrashCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("RemoveCmd", &genProp) == LT_OK) m_sRemoveCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("RezInFXDoneCommand", &genProp) == LT_OK) m_sRezInFXDoneCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("StartPaused", &genProp) == LT_OK) m_bStartPaused = genProp.m_Bool != LTFALSE;
	if (g_pLTServer->GetPropGeneric("GoForward", &genProp) == LT_OK) m_bGoForward = genProp.m_Bool != LTFALSE;
	if (g_pLTServer->GetPropGeneric("NameId", &genProp) == LT_OK) m_nNameId = (uint32)genProp.m_Long;
	if (g_pLTServer->GetPropGeneric("Behavior", &genProp) == LT_OK)
	{
		if (stricmp(genProp.m_String, "aggressive") == 0) m_eBehavior = kBehavior_Aggressive;
		else if (stricmp(genProp.m_String, "avoid") == 0) m_eBehavior = kBehavior_Avoid;
		else if (stricmp(genProp.m_String, "wander") == 0) m_eBehavior = kBehavior_Wander;
		else g_pLTServer->CPrint("AILightCycle: unknown Behavior %s. The cycle wanders.", genProp.m_String);
	}

	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	const LIGHTCYCLE_COLOR* pColor = pButes->GetColor(sColor.c_str());
	if (!pColor)
	{
		g_pLTServer->CPrint("AILightCycle: Attributes\\LightCycles.txt has no color %s. The cycle uses LightCycleRed.", sColor.c_str());
		pColor = pButes->GetColor("LightCycleRed");
	}
	if (!pColor || !pButes->GetSpeeds(pColor, m_Speeds))
	{
		g_pLTServer->CPrint("AILightCycle: no usable cycle color. The cycle does not ride.");
		return;
	}

	m_bColorValid = true;
	m_nColorId = pColor->nId;
	m_pType = pButes->GetType(pColor->nCycleType);

	SAFE_STRCPY(pStruct->m_Filename, pColor->szModelFile);
	for (uint8 i = 0; i < pColor->nNumSkins && i < MAX_MODEL_TEXTURES; i++)
	{
		SAFE_STRCPY(pStruct->m_SkinNames[i], pColor->szSkins[i]);
	}
	for (uint8 i = 0; i < pColor->nNumRenderStyles && i < MAX_MODEL_RENDERSTYLES; i++)
	{
		SAFE_STRCPY(pStruct->m_RenderStyleNames[i], pColor->szRenderStyles[i]);
	}
	pStruct->m_Flags |= FLAG_VISIBLE;
	pStruct->m_Flags2 |= FLAG2_DYNAMICDIRLIGHT;
}

float AILightCycle::GetBaseSpeed() const
{
	// LightCycles.txt: BaseSpeed += BaseSpeed * (TurboAccelRate * DifficultyModifier).
	// TurboAccelRate is the factor of the color mod; the type rate (500) would give absurd speeds.
	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nColorId);
	const LIGHTCYCLE_MOD* pMod = pColor ? CLightCycleButeMgr::Instance()->GetMod(pColor->nCycleMod) : NULL;
	int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
	nDifficulty = LTCLAMP(nDifficulty, 0, 3);
	float fModifier = CLightCycleButeMgr::Instance()->GetGlobals().fDifficultyModifier[nDifficulty];

	float fSpeed = m_Speeds.fBaseSpeed;
	if (pMod)
	{
		fSpeed += fSpeed * pMod->fTurboAccelRate * fModifier;
	}
	return LTCLAMP(fSpeed, m_Speeds.fMinSpeed, LTMAX(m_Speeds.fMinSpeed, m_Speeds.fMaxTurboSpeed));
}

LTVector AILightCycle::GetDir(int nHeading) const
{
	static const LTVector aDirs[4] = { LTVector(0, 0, 1), LTVector(1, 0, 0), LTVector(0, 0, -1), LTVector(-1, 0, 0) };
	return aDirs[nHeading & 3];
}

void AILightCycle::SetHeading(int nHeading)
{
	m_nHeading = nHeading & 3;
	LTRotation rRot(0.0f, m_nHeading * MATH_HALFPI, 0.0f);
	g_pLTServer->SetObjectRotation(m_hObject, &rRot);
}

void AILightCycle::InitialUpdate()
{
	g_pPhysicsLT->SetObjectDims(m_hObject, const_cast<LTVector*>(&kDims), 0);

	if (!m_bColorValid)
	{
		SetNextUpdate(UPDATE_NEVER);
		return;
	}

	// Stand on the floor under the spawn point.
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	IntersectQuery IQuery;
	IntersectInfo IInfo;
	IQuery.m_From = vPos + LTVector(0.0f, 100.0f, 0.0f);
	IQuery.m_To = vPos - LTVector(0.0f, 10000.0f, 0.0f);
	IQuery.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
	if (g_pLTServer->IntersectSegment(&IQuery, &IInfo))
	{
		vPos.y = IInfo.m_Point.y + kDims.y;
		g_pLTServer->SetObjectPos(m_hObject, &vPos);
	}
	else
	{
		g_pLTServer->CPrint("AILightCycle %s: no floor under the spawn point.", GetObjectName(m_hObject));
	}

	LTRotation rRot;
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);
	LTVector vF = rRot.Forward();
	if (fabsf(vF.x) > fabsf(vF.z)) SetHeading(vF.x > 0.0f ? 1 : 3);
	else SetHeading(vF.z >= 0.0f ? 0 : 2);

	m_Speed.Init(m_Speeds);
	m_Speed.SetBaseSpeed(GetBaseSpeed());
	SetNextUpdate(UPDATE_NEXT_FRAME);

	if (!m_bStartPaused)
	{
		Start();
	}
}

void AILightCycle::Start()
{
	if (m_bRunning || m_bCrashed || !g_pLightCycleMgr) return;
	m_bRunning = true;

	float fNow = g_pLTServer->GetTime();
	m_fLastTurnTime = fNow;
	m_fNextWanderTurn = fNow + GetRandom(1.5f, 4.0f);

	g_pLightCycleMgr->AddCyclist(m_hObject, this, m_nColorId, CLightCycleMgr::GetFloorPoint(m_hObject), true, m_nNameId);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nColorId);
	if (pColor && pColor->szIntroFX[0])
	{
		PlayClientFX(const_cast<char*>(pColor->szIntroFX), m_hObject);
	}
	if (pColor && pColor->szRiderFX[0])
	{
		PlayClientFX(const_cast<char*>(pColor->szRiderFX), m_hObject, LTNULL, LTNULL, FXFLAG_LOOP);
	}
	m_fRezInDoneTime = fNow + kRezInDuration;
	if (m_pType && m_pType->szIntroSound[0])
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, m_pType->szIntroSound);
	}

	if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s start color=%s behavior=%d goforward=%d speed=%.0f heading=%d", GetObjectName(m_hObject),
			pColor ? pColor->szName : "?", (int)m_eBehavior, (int)m_bGoForward, m_Speed.GetValues().fBaseSpeed, m_nHeading);
	}
}

bool AILightCycle::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Start("START");
	static CParsedMsg::CToken s_cTok_Pause("PAUSE");
	static CParsedMsg::CToken s_cTok_Resume("RESUME");
	static CParsedMsg::CToken s_cTok_Remove("REMOVE");

	if (cMsg.GetArg(0) == s_cTok_Start)
	{
		Start();
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Pause)
	{
		m_bPaused = true;
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Resume)
	{
		m_bPaused = false;
		return true;
	}
	// Test hook: "LCCRASH" crashes the cycle as a wall would, with LT_DEBUG_LIGHTCYCLE only.
	static CParsedMsg::CToken s_cTok_Crash("LCCRASH");
	if (cMsg.GetArg(0) == s_cTok_Crash && s_bDebug && m_bRunning && !m_bCrashed)
	{
		g_pLightCycleMgr->Crash(m_hObject, CLightCycleMgr::GetFloorPoint(m_hObject));
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Remove && !m_sRemoveCmd.empty())
	{
		g_pCmdMgr->Process(m_sRemoveCmd.c_str(), m_hObject, m_hObject);
	}

	return GameBase::OnTrigger(hSender, cMsg);
}

float AILightCycle::FreeDistance(const LTVector& vPos, int nHeading, float fMaxDist) const
{
	LTVector vDir = GetDir(nHeading);
	float fFree = fMaxDist;

	IntersectQuery IQuery;
	IntersectInfo IInfo;
	IQuery.m_From = vPos + LTVector(0.0f, kSensorHeight, 0.0f);
	IQuery.m_To = IQuery.m_From + vDir * fMaxDist;
	IQuery.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
	if (g_pLTServer->IntersectSegment(&IQuery, &IInfo))
	{
		fFree = LTMIN(fFree, IQuery.m_From.Dist(IInfo.m_Point));
	}

	LTVector vFloor = vPos - LTVector(0.0f, kDims.y, 0.0f);
	LTVector vHit;
	if (g_pLightCycleMgr->TestMove(m_hObject, vFloor, vFloor + vDir * fMaxDist, &vHit))
	{
		fFree = LTMIN(fFree, sqrtf((vHit.x - vFloor.x) * (vHit.x - vFloor.x) + (vHit.z - vFloor.z) * (vHit.z - vFloor.z)));
	}
	return fFree;
}

HOBJECT AILightCycle::FindPlayerCycle(LTVector& vPlayerPos, LTVector& vPlayerDir) const
{
	CPlayerObj* pPlayer = g_pCharacterMgr ? g_pCharacterMgr->FindPlayer() : NULL;
	if (!pPlayer || !g_pLightCycleMgr->IsCyclist(pPlayer->m_hObject)) return LTNULL;

	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayerPos);
	LTVector vVel;
	g_pPhysicsLT->GetVelocity(pPlayer->m_hObject, &vVel);
	vVel.y = 0.0f;
	if (vVel.MagSqr() > 1.0f)
	{
		vVel.Normalize();
		vPlayerDir = vVel;
	}
	else
	{
		LTRotation rRot;
		g_pLTServer->GetObjectRotation(pPlayer->m_hObject, &rRot);
		vPlayerDir = rRot.Forward();
	}
	return pPlayer->m_hObject;
}

bool AILightCycle::ChooseTurn(float fNow, float fLookAhead, int& nNewHeading)
{
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);

	float fAhead = FreeDistance(vPos, m_nHeading, fLookAhead);
	bool bBlocked = fAhead < fLookAhead;

	// A blocked cycle turns at once, as the retail front sensor is tested on each frame.
	if (!bBlocked && fNow - m_fLastTurnTime < kMinTimeBetweenTurns) return false;

	int nLeft = (m_nHeading + 3) & 3;
	int nRight = (m_nHeading + 1) & 3;
	float fRoomLeft = -1.0f, fRoomRight = -1.0f;
	float fScan = LTMAX(2000.0f, fLookAhead * 4.0f);

	int nWanted = -1;
	if (!bBlocked && m_eBehavior != kBehavior_Wander)
	{
		LTVector vPlayerPos, vPlayerDir;
		if (FindPlayerCycle(vPlayerPos, vPlayerDir) && m_pType && vPos.Dist(vPlayerPos) < m_pType->fPlayerNoticeDist)
		{
			LTVector vTarget = (m_eBehavior == kBehavior_Aggressive) ? vPlayerPos + vPlayerDir * kAggressiveLead : vPlayerPos;
			LTVector vTo = vTarget - vPos;
			if (m_eBehavior == kBehavior_Avoid) vTo = -vTo;
			int nAxis = (fabsf(vTo.x) > fabsf(vTo.z)) ? (vTo.x > 0.0f ? 1 : 3) : (vTo.z > 0.0f ? 0 : 2);
			if (nAxis == nLeft || nAxis == nRight)
			{
				nWanted = nAxis;
			}
		}
	}
	else if (!bBlocked && fNow >= m_fNextWanderTurn)
	{
		m_fNextWanderTurn = fNow + GetRandom(1.5f, 4.0f);
		nWanted = (GetRandom(0, 1) == 0) ? nLeft : nRight;
	}

	if (!bBlocked && nWanted < 0) return false;

	fRoomLeft = FreeDistance(vPos, nLeft, fScan);
	fRoomRight = FreeDistance(vPos, nRight, fScan);

	if (nWanted >= 0)
	{
		float fRoom = (nWanted == nLeft) ? fRoomLeft : fRoomRight;
		if (fRoom < LTMAX(kMinTurnRoom, fLookAhead)) return false;
		nNewHeading = nWanted;
		return true;
	}

	// Blocked: take the side with the most road. A side with less road than ahead only starts a zigzag.
	if (LTMAX(fRoomLeft, fRoomRight) <= fAhead)
	{
		return false;
	}
	if (fabsf(fRoomLeft - fRoomRight) < 1.0f) nNewHeading = (GetRandom(0, 1) == 0) ? nLeft : nRight;
	else nNewHeading = (fRoomLeft > fRoomRight) ? nLeft : nRight;
	return true;
}

void AILightCycle::Update()
{
	SetNextUpdate(UPDATE_NEXT_FRAME);
	float fNow = g_pLTServer->GetTime();

	if (m_fRemoveTime >= 0.0f)
	{
		if (fNow >= m_fRemoveTime)
		{
			m_fRemoveTime = -1.0f;
			g_pLTServer->RemoveObject(m_hObject);
		}
		return;
	}

	if (m_fRezInDoneTime >= 0.0f && fNow >= m_fRezInDoneTime)
	{
		m_fRezInDoneTime = -1.0f;
		if (!m_sRezInFXDoneCmd.empty())
		{
			g_pCmdMgr->Process(m_sRezInFXDoneCmd.c_str(), m_hObject, m_hObject);
		}
	}

	if (!m_bRunning || m_bPaused || m_bCrashed || !g_pLightCycleMgr) return;

	float fFrameTime = g_pLTServer->GetFrameTime();
	LTVector vCurPos;
	g_pLTServer->GetObjectPos(m_hObject, &vCurPos);
	m_Speed.SetBaseSpeed(GetBaseSpeed());
	float fWallDist = g_pLightCycleMgr->GetWallDistance(m_hObject, vCurPos - LTVector(0.0f, kDims.y, 0.0f));
	bool bNearWall = fWallDist >= 0.0f && fWallDist <= m_Speed.GetValues().fMaxWallDist;
	float fSpeed = m_Speed.Update(fFrameTime, false, false, bNearWall, GetLightCycleZone(g_pLTServer, vCurPos + LTVector(0.0f, kSensorHeight, 0.0f)));
	float fLookAhead = LTMAX(m_pType ? m_pType->fFrontSensorDist : 160.0f, fSpeed * 0.2f);

	// Retail GoForward (OBJECT.LTO 0x100046b0) only rides ahead: the cycle never turns.
	int nNewHeading;
	if (!m_bGoForward && ChooseTurn(fNow, fLookAhead, nNewHeading))
	{
		g_pLightCycleMgr->AddCorner(m_hObject, CLightCycleMgr::GetFloorPoint(m_hObject));
		if (m_bCrashed) return;
		if (s_bDebug)
		{
			LTVector vTurn = CLightCycleMgr::GetFloorPoint(m_hObject);
			g_pLTServer->CPrint("LTCYCLE ai %s turn %d -> %d at (%.0f %.0f) t=%.2f", GetObjectName(m_hObject), m_nHeading, nNewHeading,
				vTurn.x, vTurn.z, fNow);
		}
		SetHeading(nNewHeading);
		m_fLastTurnTime = fNow;
		m_Speed.OnTurn();
		if (m_pType && m_pType->szTurnSound[0])
		{
			g_pServerSoundMgr->PlaySoundFromObject(m_hObject, m_pType->szTurnSound);
		}
	}

	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	LTVector vNewPos = vPos + GetDir(m_nHeading) * (fSpeed * fFrameTime);

	IntersectQuery IQuery;
	IntersectInfo IInfo;
	IQuery.m_From = vPos + LTVector(0.0f, kSensorHeight, 0.0f);
	IQuery.m_To = vNewPos + LTVector(0.0f, kSensorHeight, 0.0f);
	IQuery.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
	if (g_pLTServer->IntersectSegment(&IQuery, &IInfo))
	{
		LTVector vHit(IInfo.m_Point.x, vPos.y - kDims.y, IInfo.m_Point.z);
		if (s_bDebug)
		{
			g_pLTServer->CPrint("LTCYCLE ai %s hits the world, free ahead %.0f, left %.0f, right %.0f, last turn %.2f s ago",
				GetObjectName(m_hObject), FreeDistance(vPos, m_nHeading, 2000.0f), FreeDistance(vPos, (m_nHeading + 3) & 3, 2000.0f),
				FreeDistance(vPos, (m_nHeading + 1) & 3, 2000.0f), fNow - m_fLastTurnTime);
		}
		g_pLightCycleMgr->Crash(m_hObject, vHit);
		return;
	}

	g_pLTServer->SetObjectPos(m_hObject, &vNewPos);
}

void AILightCycle::GivePowerup(uint8 nType)
{
	// The AI uses a turbo, a missile or a spike at once and keeps a shield for the next trail.
	if (nType == kLCPowerup_Turbo)
	{
		m_Speed.StartTurbo(CLightCycleButeMgr::Instance()->GetGlobals().fTurboTime);
	}
	else if (nType == kLCPowerup_Shield)
	{
		m_bShield = true;
	}
	else if (nType == kLCPowerup_TrailReset)
	{
		g_pLightCycleMgr->RestartTrail(m_hObject, CLightCycleMgr::GetFloorPoint(m_hObject));
	}
	else if (nType == kLCPowerup_Missile)
	{
		g_pLightCycleMgr->FireMissile(m_hObject, CLightCycleMgr::GetFloorPoint(m_hObject), GetDir(m_nHeading));
	}
	else if (nType == kLCPowerup_TrailSpike)
	{
		g_pLightCycleMgr->UseTrailSpike(m_hObject, CLightCycleMgr::GetFloorPoint(m_hObject), GetDir(m_nHeading));
	}
	else if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s: the powerup %s is not implemented for AI", GetObjectName(m_hObject),
			nType < kLCPowerup_Count ? g_aszLCPowerupNames[nType] : "?");
	}
}

bool AILightCycle::AbsorbTrailHit()
{
	if (!m_bShield) return false;
	m_bShield = false;
	return true;
}

void AILightCycle::OnLightCycleCrash(const LTVector& vPoint)
{
	DoCrash(vPoint);
}

void AILightCycle::DoCrash(const LTVector& vPoint)
{
	if (m_bCrashed) return;
	m_bCrashed = true;

	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, 0, FLAG_VISIBLE);
	m_fRemoveTime = g_pLTServer->GetTime() + kRemoveDelay;

	if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s crash at (%.0f %.0f %.0f), CrashCmd \"%s\"", GetObjectName(m_hObject),
			vPoint.x, vPoint.y, vPoint.z, m_sCrashCmd.c_str());
	}

	if (!m_sCrashCmd.empty())
	{
		g_pCmdMgr->Process(m_sCrashCmd.c_str(), m_hObject, m_hObject);
	}
}

void AILightCycle::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writebool(m_bColorValid);
	pMsg->Writeuint8(m_nColorId);
	// Bit 7 holds GoForward, so the saves of version 15 stay readable.
	pMsg->Writeuint8((uint8)m_eBehavior | (m_bGoForward ? 0x80 : 0));
	pMsg->WriteString(m_sCrashCmd.c_str());
	pMsg->WriteString(m_sRemoveCmd.c_str());
	pMsg->WriteString(m_sRezInFXDoneCmd.c_str());
	pMsg->Writebool(m_bRunning);
	pMsg->Writebool(m_bPaused);
	pMsg->Writebool(m_bCrashed);
	pMsg->Writeuint8((uint8)m_nHeading);
	// Added after the first saves of version 15: the load reads it only if it is there.
	pMsg->Writeuint32(m_nNameId);
}

void AILightCycle::Load(ILTMessage_Read *pMsg)
{
	char szCmd[1024];
	m_bColorValid = pMsg->Readbool();
	m_nColorId = pMsg->Readuint8();
	uint8 nBehavior = pMsg->Readuint8();
	m_eBehavior = (Behavior)(nBehavior & 0x7f);
	m_bGoForward = (nBehavior & 0x80) != 0;
	pMsg->ReadString(szCmd, sizeof(szCmd));
	m_sCrashCmd = szCmd;
	pMsg->ReadString(szCmd, sizeof(szCmd));
	m_sRemoveCmd = szCmd;
	pMsg->ReadString(szCmd, sizeof(szCmd));
	m_sRezInFXDoneCmd = szCmd;
	bool bRunning = pMsg->Readbool();
	m_bPaused = pMsg->Readbool();
	m_bCrashed = pMsg->Readbool();
	m_nHeading = pMsg->Readuint8() & 3;
	m_nNameId = pMsg->EOM() ? 0 : pMsg->Readuint32();

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nColorId);
	if (!m_bColorValid || !pColor || !CLightCycleButeMgr::Instance()->GetSpeeds(pColor, m_Speeds))
	{
		m_bColorValid = false;
		return;
	}
	m_pType = CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType);
	m_Speed.Init(m_Speeds);
	m_Speed.SetBaseSpeed(GetBaseSpeed());

	SetNextUpdate(UPDATE_NEXT_FRAME);

	// The trails are not saved: a riding cycle starts a new trail where it is.
	if (m_bCrashed)
	{
		g_pLTServer->RemoveObject(m_hObject);
	}
	else if (bRunning)
	{
		Start();
	}
}
