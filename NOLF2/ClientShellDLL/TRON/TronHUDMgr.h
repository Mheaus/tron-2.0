// ----------------------------------------------------------------------- //
//
// MODULE  : TronHUDMgr.h
//
// PURPOSE : Definition of derived CHUDMgr class
//
// CREATED : 11/5/01
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __TRONHUDMGR_H
#define __TRONHUDMGR_H

#include "HUDMgr.h"		// base class

#include "TRONPlayerStats.h"

// TO2 dependencies
#include "HUDCrosshair.h"
#include "HUDDamage.h"
#include "HUDDamageDir.h"
#include "HUDWeapons.h"

// Tron dependencies
#include "HUDPermissions.h"
#include "HUDVersion.h"
#include "HUDBuildNoteCount.h"
#include "HUDHealthEnergy.h"
#include "HUDArmor.h"
#include "HUDEnergyTransfer.h"
#include "HUDProgress.h"
#include "HUDChooser.h"
#include "HUDWeapon.h"
#include "HUDIONodeCam.h"
#include "HUDLightCycle.h"
#include "HUDPings.h"
#include "HUDProcedurals.h"
#include "HUDSubChooser.h"
#include "HUDCamFX.h"
#include "HUDProfiler.h"

//******************************************************************************************
//** Tron HUD Manager
//******************************************************************************************
class CTronHUDMgr: public CHUDMgr
{
public:

	CTronHUDMgr();
	~CTronHUDMgr();

	LTBOOL		Init();
	CHUDPings*	GetPings() { return &m_Pings; }
	CHUDProcedurals*	GetProcedurals() { return &m_Procedurals; }
	CHUDArmor*	GetArmor() { return &m_Armor; }

protected:

	CHUDCrosshair		m_Crosshair;
	CHUDWeapons			m_Weapons;

	// New Tron items
	CHUDPermissions		m_Permissions;
	CHUDVersion			m_Version;
	CHUDBuildNoteCount	m_BuildNoteCount;
	CHUDDamageDir		m_DamageDir;
	CHUDHealthEnergy	m_HealthEnergy;
	CHUDArmor			m_Armor;
	CHUDEnergyTransfer	m_EnergyTrans;
	CHUDProgress		m_Progress;
	CHUDWpnChooser		m_WpnChooser;
	CHUDAmmoChooser		m_AmmoChooser;
	CHUDLightCycle		m_LightCycle;
	CHUDWeapon			m_Weapon;
	CHUDIONodeCam		m_IONodeCam;
	CHUDPings			m_Pings;
	CHUDProcedurals		m_Procedurals;
	CHUDSubChooser		m_SubChooser;
	CHUDCamFX			m_CamFX;
	CHUDProfiler		m_Profiler;
};
extern CHUDCrosshair*		g_pCrosshair;

#endif // __TRONHUDMGR_H
