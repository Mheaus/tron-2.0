// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleSpectator.cpp
//
// PURPOSE : The spectator camera of the multiplayer light cycle game (retail game type 7)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "LightCycleSpectator.h"
#include "LightCycleClientMgr.h"
#include "LightCycleMPClient.h"
#include "SpectatorObjectFX.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "HUDMgr.h"
#include "SFXMgr.h"

namespace
{
	const float kFlyAcceleration = 800000.0f;	// CSHELL 0x101ede1c

	bool IsLightCycleGame()
	{
		return g_pGameClientShell && g_pGameClientShell->GetGameType() == eGameTypeMultiplayerLightcycles;
	}

	void PlacePlayer(const LTVector& vPos)
	{
		CMoveMgr* pMoveMgr = g_pPlayerMgr->GetMoveMgr();
		if (pMoveMgr->GetObject())
			g_pLTClient->SetObjectPos(pMoveMgr->GetObject(), &vPos);
		if (pMoveMgr->GetServerObject())
			g_pLTClient->SetObjectPos(pMoveMgr->GetServerObject(), &vPos);
	}
}

CLightCycleSpectator& CLightCycleSpectator::Instance()
{
	static CLightCycleSpectator s_Instance;
	return s_Instance;
}

CLightCycleSpectator::CLightCycleSpectator()
{
	m_bOn = false;
	m_bCycle = false;
	m_hTarget = LTNULL;
	m_fCycleYaw = 0.0f;
	m_pLabel = LTNULL;
}

void CLightCycleSpectator::Term()
{
	if (m_pLabel)
		g_pFontManager->DestroyPolyString(m_pLabel);
	m_pLabel = LTNULL;
}

void CLightCycleSpectator::Clear()
{
	m_bOn = false;
	m_bCycle = false;
	m_hTarget = LTNULL;
	CLightCycleClientMgr::Instance().WatchCycle(LTNULL);
}

// Retail 0x100fe430: the point after hAfter, or the first point if hAfter is NULL.
CSpectatorObjectFX* CLightCycleSpectator::FindPoint(HOBJECT hAfter, bool bPrimaryOnly) const
{
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_SPECTATOROBJECT_ID);
	if (!pList)
		return LTNULL;
	bool bFound = (hAfter == LTNULL);
	for (int i = 0; i < pList->GetSize(); i++)
	{
		CSpectatorObjectFX* pPoint = static_cast<CSpectatorObjectFX*>((*pList)[i]);
		if (!pPoint)
			continue;
		if (!bFound)
			bFound = (pPoint->GetServerObj() == hAfter);
		else if (pPoint->GetServerObj() && (!bPrimaryOnly || pPoint->IsPrimary()))
			return pPoint;
	}
	return LTNULL;
}

// Retail 0x100b0d30.
void CLightCycleSpectator::Next()
{
	if (!IsLightCycleGame())
		return;

	CLightCycleClientMgr& cycles = CLightCycleClientMgr::Instance();
	const CSpectatorObjectFX* pPoint = m_hTarget ? FindPoint(m_hTarget, false) : LTNULL;
	HOBJECT hCycle = pPoint ? LTNULL : cycles.GetNextRider(m_hTarget);
	if (!pPoint && !hCycle)
	{
		pPoint = FindPoint(LTNULL, true);
		if (!pPoint)
			pPoint = FindPoint(LTNULL, false);
	}

	m_bOn = true;
	m_bCycle = (hCycle != LTNULL);
	m_hTarget = pPoint ? pPoint->GetServerObj() : hCycle;
	g_pLTClient->CPrint("LightCycleSpectator: watches %s.", hCycle ? "a cycle" : (pPoint ? "from a point" : "from its place, because the world has no point yet"));

	CMoveMgr* pMoveMgr = g_pPlayerMgr->GetMoveMgr();
	if (pMoveMgr->GetObject())
		g_pCommonLT->SetObjectFlags(pMoveMgr->GetObject(), OFT_Flags, 0, FLAG_GRAVITY);
	pMoveMgr->GetVehicleMgr()->SetPhysicsModel(PPM_NORMAL);
	cycles.WatchCycle(hCycle);
	if (pPoint)
		GoToPoint(*pPoint);
	else
		FollowCycle();
}

void CLightCycleSpectator::GoToPoint(const CSpectatorObjectFX& point)
{
	LTVector vPos;
	g_pLTClient->GetObjectPos(point.GetServerObj(), &vPos);
	PlacePlayer(vPos);
	const LTVector& vRotation = point.GetRotationEuler();
	g_pPlayerMgr->SetPitch(vRotation.x);
	g_pPlayerMgr->SetYaw(vRotation.y);
	g_pPlayerMgr->SetRoll(vRotation.z);
	const LTRotation rRot(vRotation.x, vRotation.y, vRotation.z);
	if (g_pPlayerMgr->GetMoveMgr()->GetObject())
		g_pLTClient->SetObjectRotation(g_pPlayerMgr->GetMoveMgr()->GetObject(), &rRot);
}

// Retail 0x100b10b0 and 0x100b132c.
void CLightCycleSpectator::FollowCycle()
{
	if (!IsWatchingCycle() || !m_hTarget)
		return;
	LTVector vPos;
	g_pLTClient->GetObjectPos(m_hTarget, &vPos);
	PlacePlayer(vPos);

	LTRotation rRot;
	g_pLTClient->GetObjectRotation(m_hTarget, &rRot);
	const LTVector vForward = rRot.Forward();
	// The cycles ride along the two axes of the grid.
	m_fCycleYaw = MATH_HALFPI * floorf(atan2f(vForward.x, vForward.z) / MATH_HALFPI + 0.5f);
	g_pPlayerMgr->SetYaw(m_fCycleYaw);
}

// Retail 0x100b0e80: the mode ends, and the camera pans out over the place of the derez.
void CLightCycleSpectator::OnCycleGone(HOBJECT hCycle)
{
	if (!hCycle || hCycle != m_hTarget)
		return;
	m_bOn = false;
	m_bCycle = false;
	m_hTarget = LTNULL;
	CLightCycleClientMgr::Instance().StartWatchPan();
}

// Retail 0x100a3970 and 0x10017b70. The retail key is the space bar itself, not a command.
bool CLightCycleSpectator::OnKeyDown(int nKey)
{
	if (nKey != SDLK_SPACE || !IsLightCycleGame() || (g_pChatInput && g_pChatInput->IsVisible()))
		return false;
	CLightCycleMPClient::Instance().RequestSkip();
	if (!m_bOn && (CLightCycleMPClient::Instance().IsWaitingForStart() || CLightCycleClientMgr::Instance().IsLocalRacing()))
		return false;
	Next();
	return true;
}

// Retail 0x100ed050. The retail right vector stays level, and the forward vector follows the view.
bool CLightCycleSpectator::UpdateMotion(HOBJECT hObject, uint32 dwControlFlags, float fSpeedMul) const
{
	if (!IsLightCycleGame() || !hObject)
		return false;
	const LTVector vZero(0.0f, 0.0f, 0.0f);
	g_pPhysicsLT->SetVelocity(hObject, &vZero);

	LTVector vAccel = vZero;
	if (m_bOn && !m_bCycle)
	{
		LTRotation rRot;
		g_pPlayerMgr->GetCameraRotation(rRot);
		const LTVector vForward = rRot.Forward() * (kFlyAcceleration * fSpeedMul);
		LTVector vRight = rRot.Right() * (kFlyAcceleration * fSpeedMul);
		vRight.y = 0.0f;
		if (dwControlFlags & BC_CFLG_FORWARD)
			vAccel += vForward;
		if (dwControlFlags & BC_CFLG_REVERSE)
			vAccel -= vForward;
		if (dwControlFlags & BC_CFLG_STRAFE_LEFT)
			vAccel -= vRight;
		if (dwControlFlags & BC_CFLG_STRAFE_RIGHT)
			vAccel += vRight;
	}
	g_pPhysicsLT->SetAcceleration(hObject, &vAccel);
	return true;
}

// Retail 0x100c5450.
void CLightCycleSpectator::RenderLabel()
{
	if (!m_bOn || !IsLightCycleGame())
		return;
	if (!m_pLabel)
		m_pLabel = g_pFontManager->CreateFormattedPolyString(g_pInterfaceResMgr->GetFont(g_pLayoutMgr->GetHelpFont()), "SPECTATOR MODE");
	if (!m_pLabel)
		return;
	uint32 nWidth = 0, nHeight = 0;
	g_pLTClient->GetSurfaceDims(g_pLTClient->GetScreenSurface(), &nWidth, &nHeight);
	m_pLabel->SetColor(0xFFFFFFFF);
	m_pLabel->SetCharScreenHeight((uint8)(g_pLayoutMgr->GetHelpSize() * g_pInterfaceResMgr->GetYRatio()));
	m_pLabel->SetPosition(0.0f, (float)nHeight - m_pLabel->GetHeight());
	m_pLabel->Render();
}
