// HUD item that shows the current weapon at the top right (retail CHUDWeapon).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "HUDWeapon.h"
#include "TRONPlayerStats.h"
#include "TronInterfaceMgr.h"
#include "TronLayoutMgr.h"
#include "SubroutineMgr.h"
#include "WeaponChooser.h"

namespace
{
	// Retail reads the box textures from HUDLayout0 only.
	const char* const kTexTag = "HUDLayout0";
	const float kIconSize = 64.0f;

	HTEXTURE LoadLayoutTexture(const char* szKey)
	{
		char szName[128] = "";
		g_pLayoutMgr->GetString(kTexTag, szKey, szName, sizeof(szName));
		HTEXTURE hTex = szName[0] ? g_pInterfaceResMgr->GetTexture(szName) : LTNULL;
		if (!hTex)
			g_pLTClient->CPrint("ERROR CHUDWeapon: cannot load %s '%s'", szKey, szName);
		return hTex;
	}
}

CHUDWeapon* g_pHUDWeapon = LTNULL;

CHUDWeapon::CHUDWeapon()
{
	m_UpdateFlags = kHUDWeapons;

	m_fScale = 0.0f;
	m_nWeaponID = WMGR_INVALID_ID;
	m_eState = kHidden;
	m_fStateTime = 0.0f;
	m_fAnimTime = 0.25f;
	m_hBaseTex = LTNULL;
	m_hCorruptTex = LTNULL;
	m_hWeaponTex = LTNULL;
}

LTBOOL CHUDWeapon::Init()
{
	g_pHUDWeapon = this;
	g_pDrawPrim->SetRGBA(&m_BasePrim, argbWhite);
	g_pDrawPrim->SetRGBA(&m_WeaponPrim, argbWhite);
	g_pDrawPrim->SetUVWH(&m_WeaponPrim, 0.0f, 0.0f, 1.0f, 1.0f);

	UpdateLayout();

	m_eState = kHidden;
	m_fStateTime = 0.0f;
	m_nWeaponID = WMGR_INVALID_ID;

	// Retail also shows the shots left. The port has no weapon energy cost.
	g_pLTClient->CPrint("CHUDWeapon: the port has no energy cost per shot. The box shows no shot count.");
	return LTTRUE;
}

void CHUDWeapon::Term()
{
	if (g_pHUDWeapon == this)
		g_pHUDWeapon = LTNULL;
}

// Retail CSHELL.DLL 1003eba0: the box hides while the weapon chooser is open.
void CHUDWeapon::UpdateState()
{
	bool bVisible = !g_pInterfaceMgr->GetWeaponChooser()->IsOpen();
	float fFrameTime = g_pLTClient->GetFrameTime();

	switch (m_eState)
	{
	case kFadingIn:
		if (!bVisible)
		{
			m_eState = kFadingOut;
			m_fStateTime = m_fAnimTime - m_fStateTime;
		}
		else if ((m_fStateTime += fFrameTime) >= m_fAnimTime)
			m_eState = kShown;
		break;

	case kShown:
		if (!bVisible)
		{
			m_eState = kFadingOut;
			m_fStateTime = 0.0f;
		}
		break;

	case kFadingOut:
		if (bVisible)
		{
			m_eState = kFadingIn;
			m_fStateTime = m_fAnimTime - m_fStateTime;
		}
		else if ((m_fStateTime += fFrameTime) >= m_fAnimTime)
			m_eState = kHidden;
		break;

	case kHidden:
		if (bVisible)
		{
			m_eState = kFadingIn;
			m_fStateTime = 0.0f;
		}
		break;
	}
}

bool CHUDWeapon::GetIconPos(float& x, float& y) const
{
	x = m_WeaponPrim.verts[0].x;
	y = m_WeaponPrim.verts[0].y;
	return true;
}

bool CHUDWeapon::IsWeaponCorrupt() const
{
	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(m_nWeaponID);
	if (!pWeapon || !pWeapon->szSubroutineNeeded || !pWeapon->szSubroutineNeeded[0])
		return false;
	const PlayerSubroutine* pSub = g_pSubroutineMgr->FindOwnedSubroutine(pWeapon->szSubroutineNeeded);
	return pSub && pSub->eState == SUBSTATE_CORRUPT;
}

void CHUDWeapon::Render()
{
	UpdateState();

	// Retail draws the box only when it is fully shown.
	if (m_eState != kShown)
		return;

	HTEXTURE hBase = IsWeaponCorrupt() ? m_hCorruptTex : m_hBaseTex;
	if (!hBase)
		return;

	SetRenderState();
	g_pDrawPrim->SetTexture(hBase);
	g_pDrawPrim->DrawPrim(&m_BasePrim);

	if (m_hWeaponTex)
	{
		g_pDrawPrim->SetTexture(m_hWeaponTex);
		g_pDrawPrim->DrawPrim(&m_WeaponPrim);
	}
}

void CHUDWeapon::Update()
{
	if (m_fScale != g_pInterfaceResMgr->GetXRatio())
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}

	uint8 nWeaponID = g_pTronPlayerStats->GetCurWeapon();
	if (m_nWeaponID == nWeaponID)
		return;

	m_nWeaponID = nWeaponID;
	m_hWeaponTex = LTNULL;
	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(nWeaponID);
	if (pWeapon)
	{
		std::string icon = pWeapon->GetNormalIcon();
		m_hWeaponTex = g_pInterfaceResMgr->GetTexture(icon.c_str());
		if (!m_hWeaponTex)
			g_pLTClient->CPrint("ERROR CHUDWeapon: weapon %s has no icon '%s'", pWeapon->szName, icon.c_str());
	}
}

void CHUDWeapon::UpdateLayout()
{
	CTronLayoutMgr* pLayout = (CTronLayoutMgr*)g_pLayoutMgr;
	int nLayout = GetConsoleInt("HUDLayout", 0);

	m_hBaseTex = LoadLayoutTexture("ChooserTexHi");
	m_hCorruptTex = LoadLayoutTexture("ChooserCorruptTexHi");

	uint32 w = 0, h = 0;
	if (m_hBaseTex)
		g_pTexInterface->GetTextureDims(m_hBaseTex, w, h);
	g_pDrawPrim->SetUVWH(&m_BasePrim, 0.0f, 0.0f, 0.99f, 0.99f);

	char szTag[32];
	sprintf(szTag, "HUDLayout%d", nLayout);
	if (!g_pLayoutMgr->HasValue(szTag, "WeaponIndicatorAnimTime"))
		sprintf(szTag, "HUDLayout0");
	m_fAnimTime = g_pLayoutMgr->GetFloat(szTag, "WeaponIndicatorAnimTime", 0.25f);

	LTIntPt offset = pLayout->GetHUDPoint(nLayout, "WeaponIndicatorOffset");
	LTIntPt iconOffset = pLayout->GetHUDPoint(nLayout, "WeaponIndicatorIconOffset");

	float x = 640.0f * g_pInterfaceResMgr->GetXRatio() - (float)w - (float)offset.x;
	float y = (float)offset.y;
	g_pDrawPrim->SetXYWH(&m_BasePrim, x, y, (float)w, (float)h);
	g_pDrawPrim->SetXYWH(&m_WeaponPrim, x + (float)iconOffset.x, y + (float)iconOffset.y, kIconSize, kIconSize);
}
