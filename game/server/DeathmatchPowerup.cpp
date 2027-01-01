#include "StdAfx.h"
#include "DeathmatchPowerup.h"
#include "TronPlayerObj.h"
#include "CommandMgr.h"
#include "ServerUtilities.h"
#include "ParsedMsg.h"
#include "DeathmatchPowerupShared.h"

LINKFROM_MODULE( DeathmatchPowerup );

BEGIN_CLASS(DeathmatchPowerup)
	ADD_STRINGPROP(Type, "")
	ADD_REALPROP(RespawnTime, -1.0f)
	ADD_STRINGPROP(PickupCommand, "")
	ADD_BOOLPROP(AllowInCustom, LTTRUE)
	ADD_VECTORPROP_VAL_FLAG(Dims, 16.0f, 16.0f, 16.0f, PF_DIMS)
END_CLASS_DEFAULT_FLAGS(DeathmatchPowerup, GameBase, NULL, NULL, CF_ALWAYSLOAD)

CMDMGR_BEGIN_REGISTER_CLASS(DeathmatchPowerup)
CMDMGR_END_REGISTER_CLASS(DeathmatchPowerup, GameBase)

// Retail constructor 0x10019320: the power-up is available (+0x48) and RespawnTime (+0x50) is -1.
DeathmatchPowerup::DeathmatchPowerup()
	: m_nType(-1), m_fRespawnTime(-1.0f), m_bAllowInCustom(true), m_bAvailable(true)
{
}

DeathmatchPowerup::~DeathmatchPowerup()
{
	if (m_hPickupFX)
		g_pLTServer->RemoveObject(m_hPickupFX);
}

uint32 DeathmatchPowerup::EngineMessageFn(uint32 messageID, void* pData, LTFLOAT fData)
{
	switch (messageID)
	{
	case MID_PRECREATE:
		if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
		{
			ReadProps();
			ObjectCreateStruct* pStruct = (ObjectCreateStruct*)pData;
			pStruct->m_Flags |= FLAG_TOUCH_NOTIFY | FLAG_GOTHRUWORLD;
		}
		break;

	case MID_INITIALUPDATE:
		if (fData != INITIALUPDATE_SAVEGAME)
			InitialUpdate();
		break;

	case MID_UPDATE:
		Update();
		break;

	case MID_TOUCHNOTIFY:
		OnTouch((HOBJECT)pData);
		break;

	default:
		break;
	}
	return GameBase::EngineMessageFn(messageID, pData, fData);
}

// Retail 0x10019720 reads Type (+0x54), PickupCommand (+0x4c), RespawnTime (+0x50) and AllowInCustom (+0x59).
void DeathmatchPowerup::ReadProps()
{
	GenericProp gp;
	if (g_pLTServer->GetPropGeneric("Type", &gp) == LT_OK)
		m_sType = gp.m_String;
	m_nType = DMPowerup::TypeFromName(m_sType.c_str());
	if (g_pLTServer->GetPropGeneric("PickupCommand", &gp) == LT_OK)
		m_sPickupCommand = gp.m_String;
	if (g_pLTServer->GetPropGeneric("RespawnTime", &gp) == LT_OK)
		m_fRespawnTime = gp.m_Float;
	if (g_pLTServer->GetPropGeneric("AllowInCustom", &gp) == LT_OK)
		m_bAllowInCustom = !!gp.m_Bool;
}

void DeathmatchPowerup::InitialUpdate()
{
	if (m_nType < 0)
		g_pLTServer->CPrint("DeathmatchPowerup %s: unknown Type \"%s\". The power-up has no effect on the player.", GetObjectName(m_hObject), m_sType.c_str());

	// Retail 0x10019538 to 0x10019677: one size for all, whatever "Dims" says, and the power-up lies on what is below it.
	LTVector vDims(54.0f, 16.0f, 54.0f);
	g_pPhysicsLT->SetObjectDims(m_hObject, &vDims, 0);
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = vPos;
	query.m_To = vPos + LTVector(0.0f, -10000.0f, 0.0f);
	query.m_Flags = IGNORE_NONSOLID | INTERSECT_OBJECTS | INTERSECT_HPOLY;
	if (g_pLTServer->IntersectSegment(&query, &info))
	{
		vPos.y = info.m_Point.y + vDims.y + 0.1f;
		g_pLTServer->SetObjectPos(m_hObject, &vPos);
	}

	SetNextUpdate(UPDATE_NEVER);
	SetAvailable(true);
}

void DeathmatchPowerup::Update()
{
	if (!m_bAvailable && m_RespawnTimer.On() && m_RespawnTimer.Stopped())
	{
		m_RespawnTimer.Stop();
		SetAvailable(true);
		SetNextUpdate(UPDATE_NEVER);
		return;
	}
	SetNextUpdate(UPDATE_NEXT_FRAME);
}

std::string DeathmatchPowerup::FXName(const char* szSuffix) const
{
	return std::string("WORLDS_dmpowerup_") + m_sType + szSuffix;
}

// Retail 0x10019af0 and 0x10019b70: an available power-up shows the looping "<Type>_pickup" effect.
void DeathmatchPowerup::SetAvailable(bool bAvailable)
{
	m_bAvailable = bAvailable;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, bAvailable ? FLAG_TOUCH_NOTIFY : 0, FLAG_TOUCH_NOTIFY);

	if (!bAvailable)
	{
		if (m_hPickupFX)
			g_pLTServer->RemoveObject(m_hPickupFX);
		m_hPickupFX = LTNULL;
		return;
	}
	if (m_hPickupFX)
		return;

	HCLASS hClass = g_pLTServer->GetClass("SpecialFX");
	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	g_pLTServer->GetObjectPos(m_hObject, &ocs.m_Pos);
	g_pLTServer->GetObjectRotation(m_hObject, &ocs.m_Rotation);
	char szProps[256];
	LTSNPrintF(szProps, sizeof(szProps), "FxName %s;Loop 1;SmoothShutdown 0", FXName("_pickup").c_str());
	BaseClass* pFX = hClass ? (BaseClass*)g_pLTServer->CreateObjectProps(hClass, &ocs, szProps) : LTNULL;
	if (!pFX)
	{
		g_pLTServer->CPrint("DeathmatchPowerup %s: cannot create the %s effect.", GetObjectName(m_hObject), FXName("_pickup").c_str());
		return;
	}
	m_hPickupFX = pFX->m_hObject;
}

void DeathmatchPowerup::CreateTouchFX()
{
	HCLASS hClass = g_pLTServer->GetClass("SpecialFX");
	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	g_pLTServer->GetObjectPos(m_hObject, &ocs.m_Pos);
	g_pLTServer->GetObjectRotation(m_hObject, &ocs.m_Rotation);
	char szProps[256];
	LTSNPrintF(szProps, sizeof(szProps), "FxName %s;Loop 0;OneTime 1", FXName("_touch").c_str());
	if (!hClass || !g_pLTServer->CreateObjectProps(hClass, &ocs, szProps))
		g_pLTServer->CPrint("DeathmatchPowerup %s: cannot create the %s effect.", GetObjectName(m_hObject), FXName("_touch").c_str());
}

// Retail ObjectTouch (0x10019890): only a CTronPlayerObj takes the power-up. Retail sends the object
// message 0x3ee with the type index to the player (handler 0x10069860). The port calls the handler directly.
void DeathmatchPowerup::OnTouch(HOBJECT hToucher)
{
	if (!m_bAvailable || !hToucher)
		return;
	if (!IsKindOf(hToucher, "CTronPlayerObj"))
		return;
	CTronPlayerObj* pPlayer = (CTronPlayerObj*)g_pLTServer->HandleToObject(hToucher);
	if (!pPlayer || pPlayer->IsDead())
		return;

	pPlayer->TakeDeathmatchPowerup(m_nType);

	CreateTouchFX();

	if (!m_sPickupCommand.empty())
	{
		if (g_pCmdMgr->IsValidCmd(m_sPickupCommand.c_str()))
			g_pCmdMgr->Process(m_sPickupCommand.c_str(), m_hObject, hToucher);
		else
			g_pLTServer->CPrint("DeathmatchPowerup %s: invalid PickupCommand %s.", GetObjectName(m_hObject), m_sPickupCommand.c_str());
	}

	SetAvailable(false);
	if (m_fRespawnTime > 0.0f)
	{
		m_RespawnTimer.Start(m_fRespawnTime);
		SetNextUpdate(UPDATE_NEXT_FRAME);
	}
}

// Retail registers the messages ON, OFF and REMOVE (0x10019bf8..0x10019c66). REMOVE removes the object (0x10019d5c).
bool DeathmatchPowerup::OnTrigger(HOBJECT hSender, const CParsedMsg& cMsg)
{
	static CParsedMsg::CToken s_cTok_On("ON");
	static CParsedMsg::CToken s_cTok_Off("OFF");
	static CParsedMsg::CToken s_cTok_Remove("REMOVE");

	if (cMsg.GetArg(0) == s_cTok_On)
	{
		m_RespawnTimer.Stop();
		SetAvailable(true);
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Off)
	{
		m_RespawnTimer.Stop();
		SetAvailable(false);
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Remove)
	{
		g_pLTServer->RemoveObject(m_hObject);
		return true;
	}
	return GameBase::OnTrigger(hSender, cMsg);
}
