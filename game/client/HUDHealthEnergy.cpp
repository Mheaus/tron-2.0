// ----------------------------------------------------------------------- //
//
// MODULE  : HUDHealthEnergy.cpp
//
// PURPOSE : HUDItem to display health cache and energy
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "HUDHealthEnergy.h"
#include "PlayerStats.h"
#include "InterfaceMgr.h"
#include "TronLayoutMgr.h"
#include "TronPlayerMgr.h"
#include "TronTargetMgr.h"
#include <algorithm>

//******************************************************************************************
//**
//** HUD health cache and energy display
//**
//******************************************************************************************

// The retail HUD reads its geometry from [HUDLayout<n>] in LAYOUT.TXT.
// Texture rects are in pixels of INTERFACE/HUD/HUD.DTX. Offsets are in screen pixels,
// they are not scaled, and they start at the bottom centre of the screen.
// The health group goes right from the centre. The energy group is its mirror image.

namespace
{
	const uint32 argbBar			= 0xC0FFFFFF;
	const uint32 argbPlasma[4]		= { 0x40808080, 0x40808080, 0x40804000, 0x40800000 };
	const float kPlasmaPeriod		= 20.0f;
	const float kCostMarkerSize		= 32.0f;
}

CHUDHealthEnergy::CHUDHealthEnergy()
{
	m_UpdateFlags = kHUDHealth | kHUDEnergy;
	m_fScale = 0.0f;
	m_iHealth = m_iHealthMax = m_iEnergyMax = 0;
	m_fEnergy = 0.0f;
	m_iHealthWidth = m_iEnergyWidth = 0;
	m_hHUDTex = LTNULL;
	m_hPlasmaTex = LTNULL;
	m_hCostTex = LTNULL;
	m_fPlasmaTime = 0.0f;
	m_fTexWidth = m_fTexHeight = 1.0f;
	m_iFontNum = 0;
	m_iFontSize = 0;
	m_pHealthStr = LTNULL;
	m_pEnergyStr = LTNULL;
}


LTBOOL CHUDHealthEnergy::Init()
{
	m_hHUDTex = g_pInterfaceResMgr->GetTexture("interface\\hud\\hud.dtx");
	uint32 w = 0, h = 0;
	if (m_hHUDTex && g_pTexInterface->GetTextureDims(m_hHUDTex, w, h) == LT_OK && w && h)
	{
		m_fTexWidth = (float)w;
		m_fTexHeight = (float)h;
	}
	else
	{
		g_pLTClient->CPrint("ERROR CHUDHealthEnergy: cannot load interface\\hud\\hud.dtx");
	}

	m_hPlasmaTex = g_pInterfaceResMgr->GetTexture("interface\\hud\\plasma.dtx");
	if (!m_hPlasmaTex)
		g_pLTClient->CPrint("ERROR CHUDHealthEnergy: cannot load interface\\hud\\plasma.dtx");

	m_hCostTex = g_pInterfaceResMgr->GetTexture("interface\\hud\\energy_indicator.dtx");
	if (m_hCostTex && g_pTexInterface->GetTextureDims(m_hCostTex, w, h) == LT_OK && w && h)
		g_pDrawPrim->SetUVWH(&m_CostMarker, 0.5f / w, 0.5f / h, 1.0f - 1.0f / w, 1.0f - 1.0f / h);
	else
		g_pLTClient->CPrint("ERROR CHUDHealthEnergy: cannot load interface\\hud\\energy_indicator.dtx");
	g_pDrawPrim->SetRGBA(&m_CostMarker, argbWhite);

	for (int i = 0; i < 4; ++i)
		g_pDrawPrim->SetRGBA(&m_Plasma[i], argbPlasma[i]);
	g_pDrawPrim->SetRGBA(&m_HealthBG, argbWhite);
	g_pDrawPrim->SetRGBA(&m_EnergyBG, argbWhite);
	g_pDrawPrim->SetRGBA(&m_HealthBar, argbBar);
	g_pDrawPrim->SetRGBA(&m_EnergyBar, argbWhite);
	g_pDrawPrim->SetRGBA(&m_EnergyTransfer, argbBar);

	UpdateLayout();
	return LTTRUE;
}

void CHUDHealthEnergy::Term()
{
	if (m_pHealthStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pHealthStr);
		m_pHealthStr = LTNULL;
	}
	if (m_pEnergyStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pEnergyStr);
		m_pEnergyStr = LTNULL;
	}
}

void CHUDHealthEnergy::Render()
{
	if (!IsVisible())
		return;

	if (!m_hHUDTex)
		return;

	SetRenderState();

	DrawHUDPrim(m_HealthBG);
	DrawHUDPrim(m_EnergyBG);
	DrawHUDPrim(m_HealthBar);
	DrawHUDPrim(m_EnergyBar);

	RenderPlasma();

	if (m_pHealthStr)
		m_pHealthStr->Render();
	if (m_pEnergyStr)
		m_pEnergyStr->Render();

	RenderEnergyCost();
}

// Retail CSHELL.DLL 1002a22f. A marker on the energy bar shows the energy that stays after the player
// pays the target of the crosshair. During the transfer, a second bar shows the energy paid so far.
void CHUDHealthEnergy::RenderEnergyCost()
{
	CTronTargetMgr *pTargetMgr = g_pTronPlayerMgr->GetTronTargetMgr();
	if (!pTargetMgr || !pTargetMgr->IsEnergyRequired() || !pTargetMgr->GetEnergyRequired() || !m_iEnergyMax)
		return;

	float fLeft = (m_fEnergy - (float)pTargetMgr->GetEnergyRequired()) / (float)m_iEnergyMax * m_iEnergyWidth;
	if (fLeft < 1.0f)
		return;

	if (m_hCostTex)
	{
		g_pDrawPrim->SetXYWH(&m_CostMarker, m_EnergyBar.verts[1].x - fLeft - kCostMarkerSize / 2.0f,
			m_EnergyBar.verts[2].y - kCostMarkerSize, kCostMarkerSize, kCostMarkerSize);
		g_pDrawPrim->SetTexture(m_hCostTex);
		g_pDrawPrim->DrawPrim(&m_CostMarker);
	}

	if (g_pTronPlayerMgr->IsTransferringEnergy())
		DrawHUDPrim(m_EnergyTransfer);
}

// Retail CSHELL.DLL 1002a02c. The two parts of each bar slide over the texture at different speeds.
// The last part takes its texture width from the energy, although it is on the health bar.
void CHUDHealthEnergy::RenderPlasma()
{
	m_fPlasmaTime = fmodf(m_fPlasmaTime + g_pLTClient->GetFrameTime(), kPlasmaPeriod);
	if (!m_hPlasmaTex)
		return;

	float fHealth = m_iHealthWidth ? (m_HealthBar.verts[1].x - m_HealthBar.verts[0].x) / m_iHealthWidth : 0.0f;
	float fEnergy = m_iEnergyWidth ? (m_EnergyBar.verts[1].x - m_EnergyBar.verts[0].x) / m_iEnergyWidth : 0.0f;
	float fSin = sinf(m_fPlasmaTime * 0.25f * MATH_CIRCLE);
	float fCos = cosf(m_fPlasmaTime * 0.25f * MATH_CIRCLE);
	float fSlowCos = cosf(m_fPlasmaTime * 0.2f * MATH_CIRCLE);

	g_pDrawPrim->SetUVWH(&m_Plasma[0], 0.0f, 0.5f + 0.4f * fSin, 0.3f * fEnergy, 0.05f);
	g_pDrawPrim->SetUVWH(&m_Plasma[1], 0.25f + 0.2f * fSlowCos, 0.5f + 0.2f * fCos, 0.5f * fEnergy, -0.1f);
	g_pDrawPrim->SetUVWH(&m_Plasma[2], 0.0f, 0.5f - 0.4f * fCos, 0.3f * fHealth, 0.05f);
	g_pDrawPrim->SetUVWH(&m_Plasma[3], 0.25f + 0.2f * fSin, 0.5f + 0.2f * fSlowCos, 0.5f * fEnergy, -0.1f);

	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_ADD);
	g_pDrawPrim->SetTexture(m_hPlasmaTex);
	g_pDrawPrim->DrawPrim(m_Plasma, 4);
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
}

void CHUDHealthEnergy::Update()
{
	if (g_pInterfaceResMgr->GetXRatio() != m_fScale)
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}

	m_iHealth = g_pPlayerStats->GetHealth();
	m_fEnergy = g_pTronPlayerStats->GetExactEnergy();
	m_iHealthMax = g_pPlayerStats->GetMaxHealth();
	m_iEnergyMax = g_pTronPlayerStats->GetMaxEnergy();

	float fHealth = m_iHealthMax ? std::min(1.0f, (float)m_iHealth / (float)m_iHealthMax) : 0.0f;
	float fEnergy = m_iEnergyMax ? std::min(1.0f, m_fEnergy / (float)m_iEnergyMax) : 0.0f;

	// The health bar shrinks to its left edge, the energy bar to its right edge.
	m_HealthBar.verts[1].x = m_HealthBar.verts[2].x = m_HealthBar.verts[0].x + m_iHealthWidth * fHealth;
	m_EnergyBar.verts[0].x = m_EnergyBar.verts[3].x = m_EnergyBar.verts[1].x - m_iEnergyWidth * fEnergy;

	for (int i = 0; i < 4; ++i)
	{
		const LT_POLYFT4 &bar = (i < 2) ? m_EnergyBar : m_HealthBar;
		for (int v = 0; v < 4; ++v)
		{
			m_Plasma[i].verts[v].x = bar.verts[v].x;
			m_Plasma[i].verts[v].y = bar.verts[v].y;
			m_Plasma[i].verts[v].z = bar.verts[v].z;
		}
	}

	char buf[16];
	if (m_pHealthStr)
	{
		snprintf(buf, sizeof(buf), "%u", m_iHealth);
		m_pHealthStr->SetText(buf);
		PlaceText(m_pHealthStr, m_HealthTextOffset, true);
	}
	if (m_pEnergyStr)
	{
		snprintf(buf, sizeof(buf), "%u", (uint32)m_fEnergy);
		m_pEnergyStr->SetText(buf);
		PlaceText(m_pEnergyStr, m_EnergyTextOffset, false);
	}

	if (g_pTronPlayerMgr->IsTransferringEnergy() && m_iEnergyMax)
	{
		float fDrain = (float)g_pTronPlayerMgr->GetEnergyRequired() * g_pTronPlayerMgr->GetPercentEnergyTransferred();
		float fDrainWidth = std::min((float)m_iEnergyWidth, m_iEnergyWidth * fDrain / (float)m_iEnergyMax);
		m_EnergyTransfer.verts[0].x = m_EnergyTransfer.verts[3].x = m_EnergyBar.verts[0].x;
		m_EnergyTransfer.verts[1].x = m_EnergyTransfer.verts[2].x = m_EnergyBar.verts[0].x + fDrainWidth;
	}
}

// Outside a BeginDrawPrim block, each DrawPrim clears the texture when it ends.
void CHUDHealthEnergy::DrawHUDPrim(LT_POLYFT4 &poly)
{
	g_pDrawPrim->SetTexture(m_hHUDTex);
	g_pDrawPrim->DrawPrim(&poly);
}

void CHUDHealthEnergy::SetBar(LT_POLYFT4 &poly, const LTRect &texRect, float x, float y, float w, float h)
{
	g_pDrawPrim->SetXYWH(&poly, x, y, w, h);
	g_pDrawPrim->SetUVWH(&poly, texRect.left / m_fTexWidth, texRect.top / m_fTexHeight,
		(texRect.right - texRect.left) / m_fTexWidth, (texRect.bottom - texRect.top) / m_fTexHeight);
}

void CHUDHealthEnergy::PlaceText(CUIPolyString *pStr, LTIntPt offset, bool bRightJustify)
{
	float fCentreX = 320.0f * g_pInterfaceResMgr->GetXRatio();
	float fBottom = 480.0f * g_pInterfaceResMgr->GetYRatio();
	float x = fCentreX + offset.x - (bRightJustify ? pStr->GetWidth() : 0.0f);
	float y = fBottom + offset.y - pStr->GetHeight() / 2.0f;
	pStr->SetPosition((float)(int)x, (float)(int)y);
}

void CHUDHealthEnergy::UpdateLayout()
{
	CTronLayoutMgr *pLayout = (CTronLayoutMgr *)g_pLayoutMgr;
	int nLayout = GetConsoleInt("HUDLayout",0);

	float fCentreX = 320.0f * g_pInterfaceResMgr->GetXRatio();
	float fBottom = 480.0f * g_pInterfaceResMgr->GetYRatio();

	float fBarHeight = (float)pLayout->GetHUDInt(nLayout, "BarHeight");
	m_iHealthWidth = pLayout->GetHUDInt(nLayout, "HealthBarWidth");
	m_iEnergyWidth = pLayout->GetHUDInt(nLayout, "EnergyBarWidth");

	LTRect rTex = pLayout->GetHUDRect(nLayout, "HealthBGTex");
	LTIntPt off = pLayout->GetHUDPoint(nLayout, "HealthBGOffset");
	SetBar(m_HealthBG, rTex, fCentreX + off.x, fBottom + off.y,
		(float)(rTex.right - rTex.left), (float)(rTex.bottom - rTex.top));

	rTex = pLayout->GetHUDRect(nLayout, "EnergyBGTex");
	off = pLayout->GetHUDPoint(nLayout, "EnergyBGOffset");
	float fWidth = (float)(rTex.right - rTex.left);
	SetBar(m_EnergyBG, rTex, fCentreX + off.x - fWidth, fBottom + off.y,
		fWidth, (float)(rTex.bottom - rTex.top));

	rTex = pLayout->GetHUDRect(nLayout, "HealthTex");
	off = pLayout->GetHUDPoint(nLayout, "HealthFGOffset");
	SetBar(m_HealthBar, rTex, fCentreX + off.x, fBottom + off.y, (float)m_iHealthWidth, fBarHeight);

	rTex = pLayout->GetHUDRect(nLayout, "EnergyTex");
	off = pLayout->GetHUDPoint(nLayout, "EnergyFGOffset");
	SetBar(m_EnergyBar, rTex, fCentreX + off.x - m_iEnergyWidth, fBottom + off.y, (float)m_iEnergyWidth, fBarHeight);

	// Retail 1002aafa: the bar of the paid energy has the texture of the health bar.
	rTex = pLayout->GetHUDRect(nLayout, "HealthTex");
	SetBar(m_EnergyTransfer, rTex, fCentreX + off.x - m_iEnergyWidth, fBottom + off.y, 0.0f, fBarHeight);

	m_HealthTextOffset = pLayout->GetHUDPoint(nLayout, "HealthTextOffset");
	m_EnergyTextOffset = pLayout->GetHUDPoint(nLayout, "EnergyTextOffset");

	m_iFontNum = pLayout->GetHealthEnergyFont(nLayout);
	m_iFontSize = pLayout->GetHUDInt(nLayout, "HealthEnergyFontSize");
	CUIFont *pFont = g_pInterfaceResMgr->GetFont(m_iFontNum);

	Term();
	m_pHealthStr = g_pLTClient->GetFontManager()->CreatePolyString(pFont, "", 0.0f, 0.0f);
	m_pEnergyStr = g_pLTClient->GetFontManager()->CreatePolyString(pFont, "", 0.0f, 0.0f);
	for (CUIPolyString *pStr : {m_pHealthStr, m_pEnergyStr})
	{
		if (!pStr)
			continue;
		if (m_iFontSize > 0)
			pStr->SetCharScreenHeight((uint8)m_iFontSize);
		pStr->SetColor(argbBar);
	}
}
