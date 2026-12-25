// ----------------------------------------------------------------------- //
//
// MODULE  : HUDHealthEnergy.h
//
// PURPOSE : HUDItem to display countdown timer
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_HEALTHENERGY_H
#define __HUD_HEALTHENERGY_H

#include "HUDItem.h"

//******************************************************************************************
//** HUD countdown timer display
//******************************************************************************************
class CHUDHealthEnergy : public CHUDItem
{
public:
	CHUDHealthEnergy();

    LTBOOL      Init();
	void		Term();

    void        Render();
    void        Update();

    void        UpdateLayout();

private:
	void		DrawHUDPrim(LT_POLYFT4 &poly);
	void		SetBar(LT_POLYFT4 &poly, const LTRect &texRect, float x, float y, float w, float h);
	void		RenderPlasma();
	void		RenderEnergyCost();
	void		PlaceText(CUIPolyString *pStr, LTIntPt offset, bool bRightJustify);

	float		m_fScale;

	// Local copies only maintained to see if something has changed
	uint32		m_iHealth;
	uint32		m_iHealthMax;
	uint32		m_iEnergy;
	uint32		m_iEnergyMax;

	uint32		m_iHealthWidth;		// width of the bar at full health
	uint32		m_iEnergyWidth;		// width of the bar at full energy

	HTEXTURE	m_hHUDTex;
	HTEXTURE	m_hPlasmaTex;
	HTEXTURE	m_hCostTex;
	float		m_fPlasmaTime;
	float		m_fTexWidth;
	float		m_fTexHeight;

	LTIntPt		m_HealthTextOffset;
	LTIntPt		m_EnergyTextOffset;

	LT_POLYFT4	m_HealthBG;
	LT_POLYFT4	m_EnergyBG;
	LT_POLYFT4	m_HealthBar;
	LT_POLYFT4	m_EnergyBar;
	LT_POLYFT4	m_EnergyTransfer;
	LT_POLYFT4	m_CostMarker;
	LT_POLYFT4	m_Plasma[4];		// two on the energy bar, then two on the health bar

	int			m_iFontNum;
	int			m_iFontSize;

	CUIPolyString * m_pHealthStr;
	CUIPolyString * m_pEnergyStr;
};

#endif