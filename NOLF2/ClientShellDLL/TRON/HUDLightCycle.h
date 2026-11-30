// ----------------------------------------------------------------------- //
//
// MODULE  : HUDLightCycle.h
//
// PURPOSE : Light cycle HUD: the speedometer and the powerup icon
//           (retail CHUDLightCycleSpeedometer and CHUDLightCyclePowerupIcon)
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_LIGHT_CYCLE_H__
#define __HUD_LIGHT_CYCLE_H__

#include "HUDItem.h"
#include "HUDArchiveBin.h"
#include "LightCycleShared.h"

class CHUDLightCycle : public CHUDItem
{
	public :

		CHUDLightCycle();

		LTBOOL	Init();
		void	Term();
		void	Render();
		void	Update();
		void	UpdateLayout();

	private :

		CTexturedFrame	m_Frame;
		CUIPolyString*	m_pSpeedStr;
		int				m_nShownSpeed;
		LTIntPt			m_SpeedPos;
		int				m_nTextHeight;
		int				m_nVBorder;
		int				m_nHBorder;
		int				m_nFrameWidth;
		int				m_nFrameHeight;
		LTIntPt			m_IconPos;
		HTEXTURE		m_ahIcons[kLCPowerup_Count];
};

#endif // __HUD_LIGHT_CYCLE_H__
