#include "Stdafx.h"
#include "HUDLightCycle.h"
#include "HUDMgr.h"
#include "InterfaceMgr.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "LightCycleClientMgr.h"
#include "LightCycleButeMgr.h"
#include "RetailStrings.h"
#include <stdio.h>

namespace
{
	const uint32 kTextColor = 0xFFFFFFFF;
	// A rider that crashed stays in the roster, dimmed. Not taken from retail.
	const uint32 kCrashedColor = 0x60FFFFFF;
}

CHUDLightCycle::CHUDLightCycle()
{
	m_UpdateFlags = kHUDNone;
	m_pSpeedStr = LTNULL;
	m_nShownSpeed = -1;
	m_SpeedPos = LTIntPt(42, 8);
	m_nTextHeight = 24;
	m_nVBorder = 3;
	m_nHBorder = -28;
	m_nFrameWidth = 32;
	m_nFrameHeight = 28;
	m_IconPos = LTIntPt(320, 32);
	for (int i = 0; i < kLCPowerup_Count; i++) m_ahIcons[i] = LTNULL;
	m_nRosterFont = 4;
	m_RosterPos = LTIntPt(6, 42);
	m_nRosterTextHeight = 14;
	m_nRosterTextOffset = 4;
	m_nRosterLineOffset = 4;
	m_bRosterIconScaling = true;
	m_RosterIconSize = LTIntPt(32, 16);
}

LTBOOL CHUDLightCycle::Init()
{
	UpdateLayout();
	return LTTRUE;
}

void CHUDLightCycle::ClearRoster()
{
	for (uint32 i = 0; i < m_Roster.size(); i++)
	{
		if (m_Roster[i].pText) g_pLTClient->GetFontManager()->DestroyPolyString(m_Roster[i].pText);
	}
	m_Roster.clear();
}

void CHUDLightCycle::Term()
{
	ClearRoster();
	if (m_pSpeedStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pSpeedStr);
		m_pSpeedStr = LTNULL;
	}
}

void CHUDLightCycle::UpdateLayout()
{
	char szTag[32];
	sprintf(szTag, "HUDLayout%d", GetConsoleInt("HUDLayout", 0));

	m_SpeedPos = g_pLayoutMgr->GetPoint(szTag, "SpeedometerPos");
	m_nTextHeight = g_pLayoutMgr->GetInt(szTag, "SpeedometerTextHeight", 24);
	m_nVBorder = g_pLayoutMgr->GetInt(szTag, "SpeedometerVBorder", 3);
	m_nHBorder = g_pLayoutMgr->GetInt(szTag, "SpeedometerHBorder", -28);
	m_nFrameWidth = g_pLayoutMgr->GetInt(szTag, "SpeedometerFrameWidth", 32);
	m_nFrameHeight = g_pLayoutMgr->GetInt(szTag, "SpeedometerFrameHeight", 28);
	m_IconPos = g_pLayoutMgr->GetPoint(szTag, "PowerupIconPos");
	m_RosterPos = g_pLayoutMgr->GetPoint(szTag, "RosterPosition");
	m_nRosterTextHeight = g_pLayoutMgr->GetInt(szTag, "RosterTextHeight", 14);
	m_nRosterTextOffset = g_pLayoutMgr->GetInt(szTag, "RosterTextOffset", 4);
	m_nRosterLineOffset = g_pLayoutMgr->GetInt(szTag, "RosterLineOffset", 4);
	m_bRosterIconScaling = g_pLayoutMgr->GetInt(szTag, "RosterEnableIconScaling", 1) != 0;
	m_RosterIconSize = g_pLayoutMgr->GetPoint(szTag, "RosterIconBaseSizeIfScalingIsEnabled");

	char szName[128];
	g_pLayoutMgr->GetString(szTag, "SpeedometerTexturedFrameName", szName, sizeof(szName));
	m_Frame.Load(szName);

	for (int i = 0; i < kLCPowerup_Count; i++)
	{
		char szKey[32];
		sprintf(szKey, "PowerupIconTexture%d", i);
		szName[0] = '\0';
		g_pLayoutMgr->GetString(szTag, szKey, szName, sizeof(szName));
		m_ahIcons[i] = szName[0] ? g_pInterfaceResMgr->GetTexture(szName) : LTNULL;
	}

	Term();
	uint8 nFont = (uint8)g_pLayoutMgr->GetInt(szTag, "SpeedometerFontNum", 4);
	m_nRosterFont = nFont;
	CUIFont* pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_pSpeedStr = g_pLTClient->GetFontManager()->CreatePolyString(pFont, "0", 0.0f, 0.0f);
	if (m_pSpeedStr)
	{
		m_pSpeedStr->SetCharScreenHeight((uint8)(m_nTextHeight * g_pInterfaceResMgr->GetYRatio()));
		m_pSpeedStr->SetColor(kTextColor);
	}
	m_nShownSpeed = -1;
}

void CHUDLightCycle::Update()
{
}

void CHUDLightCycle::Render()
{
	CLightCycleClientMgr& cycleMgr = CLightCycleClientMgr::Instance();
	if (!cycleMgr.IsLocalRiding()) return;

	float fX = g_pInterfaceResMgr->GetXRatio();
	float fY = g_pInterfaceResMgr->GetYRatio();

	SetRenderState();

	// Retail prints the speed of the cycle with %d, and 0 after a crash.
	int nSpeed = cycleMgr.IsLocalCrashed() ? 0 : (int)cycleMgr.GetLocalSpeed();
	if (m_pSpeedStr && nSpeed != m_nShownSpeed)
	{
		char szSpeed[16];
		sprintf(szSpeed, "%d", nSpeed);
		m_pSpeedStr->SetText(szSpeed);
		m_nShownSpeed = nSpeed;
	}

	if (m_pSpeedStr)
	{
		float fTextW = m_pSpeedStr->GetWidth();
		float l = m_SpeedPos.x * fX;
		float t = m_SpeedPos.y * fY;
		float r = l + LTMAX((float)m_nFrameWidth * fX, fTextW - m_nHBorder * fX);
		float b = t + LTMAX((float)m_nFrameHeight, (float)(m_nTextHeight + 2 * m_nVBorder)) * fY;
		m_Frame.Draw(l, t, r, b);
		m_pSpeedStr->SetPosition(r + m_nHBorder * fX - fTextW, t + m_nVBorder * fY);
		m_pSpeedStr->Render();
	}

	RenderRoster(fX, fY);

	uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup < kLCPowerup_Count && m_ahIcons[nPowerup])
	{
		uint32 w = 0, h = 0;
		g_pTexInterface->GetTextureDims(m_ahIcons[nPowerup], w, h);
		float fW = w * fX, fH = h * fY;
		LT_POLYFT4 poly;
		g_pDrawPrim->SetXYWH(&poly, m_IconPos.x * fX - fW / 2.0f, m_IconPos.y * fY - fH / 2.0f, fW, fH);
		g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
		g_pDrawPrim->SetRGBA(&poly, 0xFFFFFFFF);
		g_pDrawPrim->SetTexture(m_ahIcons[nPowerup]);
		g_pDrawPrim->DrawPrim(&poly);
	}
}

void CHUDLightCycle::RenderRoster(float fX, float fY)
{
	CLightCycleClientMgr& cycleMgr = CLightCycleClientMgr::Instance();
	uint32 nRiders = cycleMgr.GetNumCyclists();

	bool bSame = (m_Roster.size() == nRiders);
	for (uint32 i = 0; i < nRiders && bSame; i++)
	{
		uint8 nColorId; uint32 nNameId; bool bCrashed;
		cycleMgr.GetCyclistInfo(i, nColorId, nNameId, bCrashed);
		bSame = (m_Roster[i].nNameId == nNameId);
	}
	if (!bSame)
	{
		ClearRoster();
		CUIFont* pFont = g_pInterfaceResMgr->GetFont(m_nRosterFont);
		for (uint32 i = 0; i < nRiders; i++)
		{
			uint8 nColorId; uint32 nNameId; bool bCrashed;
			cycleMgr.GetCyclistInfo(i, nColorId, nNameId, bCrashed);
			char szName[64] = "";
			if (nNameId && !LoadRetailString((int)nNameId, szName, sizeof(szName)))
			{
				g_pLTClient->CPrint("HUDLightCycle: the retail string %u of a rider name is missing", nNameId);
			}
			RosterLine line;
			line.nNameId = nNameId;
			line.pText = g_pLTClient->GetFontManager()->CreatePolyString(pFont, szName, 0.0f, 0.0f);
			if (line.pText)
			{
				line.pText->SetCharScreenHeight((uint8)(m_nRosterTextHeight * fY));
			}
			m_Roster.push_back(line);
		}
	}

	float fTop = m_RosterPos.y * fY;
	for (uint32 i = 0; i < nRiders; i++)
	{
		uint8 nColorId; uint32 nNameId; bool bCrashed;
		cycleMgr.GetCyclistInfo(i, nColorId, nNameId, bCrashed);
		uint32 nColor = bCrashed ? kCrashedColor : kTextColor;

		float fIconW = 0.0f, fIconH = (float)m_nRosterTextHeight * fY;
		const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
		HTEXTURE hIcon = (pColor && pColor->szHUDRosterIconTex[0]) ? g_pInterfaceResMgr->GetTexture(pColor->szHUDRosterIconTex) : LTNULL;
		if (hIcon)
		{
			uint32 w = 0, h = 0;
			g_pTexInterface->GetTextureDims(hIcon, w, h);
			if (m_bRosterIconScaling && m_RosterIconSize.x > 0 && m_RosterIconSize.y > 0)
			{
				w = m_RosterIconSize.x;
				h = m_RosterIconSize.y;
			}
			fIconW = w * fX;
			fIconH = h * fY;
			LT_POLYFT4 poly;
			g_pDrawPrim->SetXYWH(&poly, m_RosterPos.x * fX, fTop, fIconW, fIconH);
			g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
			g_pDrawPrim->SetRGBA(&poly, nColor);
			g_pDrawPrim->SetTexture(hIcon);
			g_pDrawPrim->DrawPrim(&poly);
		}

		CUIPolyString* pText = (i < m_Roster.size()) ? m_Roster[i].pText : LTNULL;
		float fLineH = fIconH;
		if (pText)
		{
			float fTextH = (float)m_nRosterTextHeight * fY;
			pText->SetColor(nColor);
			pText->SetPosition(m_RosterPos.x * fX + fIconW + m_nRosterTextOffset * fX, fTop + (fIconH - fTextH) / 2.0f);
			pText->Render();
			fLineH = LTMAX(fLineH, fTextH);
		}
		fTop += fLineH + m_nRosterLineOffset * fY;
	}
}
