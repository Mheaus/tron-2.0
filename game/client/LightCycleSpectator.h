// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleSpectator.h
//
// PURPOSE : The spectator camera of the multiplayer light cycle game (retail game type 7)
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_SPECTATOR_H__
#define __LIGHT_CYCLE_SPECTATOR_H__

#include "ltbasedefs.h"

class CSpectatorObjectFX;
class CUIFormattedPolyString;

// Retail CTronPlayerMgr +0xb8 (on), +0xbc (target) and +0x230 (the cycle of the target).
class CLightCycleSpectator
{
	public :

		static CLightCycleSpectator& Instance();

		// Watches the next target: the SpectatorObjects of the world, then the cycles that ride, then the first point again.
		void	Next();
		void	Clear();
		// The cycle derezzed or left the race.
		void	OnCycleGone(HOBJECT hCycle);

		// Returns true if the key is for the spectator camera.
		bool	OnKeyDown(int nKey);

		bool	IsWatching() const { return m_bOn; }
		bool	IsWatchingCycle() const { return m_bOn && m_bCycle; }
		float	GetCycleYaw() const { return m_fCycleYaw; }

		// Puts the player on the cycle that it watches. Called in each frame, before the camera update.
		void	FollowCycle();
		// The movement of a player that is on foot in a light cycle race. Returns false in the other game types.
		bool	UpdateMotion(HOBJECT hObject, uint32 dwControlFlags, float fSpeedMul) const;

		void	RenderLabel();
		void	Term();

	private :

		CLightCycleSpectator();

		CSpectatorObjectFX*	FindPoint(HOBJECT hAfter, bool bPrimaryOnly) const;
		void	GoToPoint(const CSpectatorObjectFX& point);

		bool		m_bOn;
		bool		m_bCycle;
		HOBJECT		m_hTarget;
		float		m_fCycleYaw;
		CUIFormattedPolyString*	m_pLabel;
};

#endif // __LIGHT_CYCLE_SPECTATOR_H__
