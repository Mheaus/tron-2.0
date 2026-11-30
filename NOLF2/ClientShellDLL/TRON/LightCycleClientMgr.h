// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleClientMgr.h
//
// PURPOSE : Client light cycle manager: the trail walls of all the
//           cyclists, and the cycle of the local player (model, speed,
//           turns, crashes and the retry question)
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_CLIENT_MGR_H__
#define __LIGHT_CYCLE_CLIENT_MGR_H__

#include "LightCycleTrail.h"
#include "LightCycleButeMgr.h"
#include "LightCycleSpeed.h"
#include "iltclient.h"
#include "ClientFXMgr.h"
#include <vector>

class CLightCycleClientMgr
{
	public :

		static CLightCycleClientMgr& Instance();

		void	OnMessage(ILTMessage_Read* pMsg);
		void	OnEnterWorld();
		void	OnExitWorld();

		// Called once each frame, after the player update.
		void	Update();

		// The player physics model changes to or from PPM_LIGHTCYCLE.
		void	OnLocalCycleOn(bool bOn);

		bool	IsLocalRiding() const { return m_bLocalOn; }
		bool	IsLocalCrashed() const { return m_bLocalCrashed; }

		// Speed of the local cycle in units per second. The vehicle manager moves the player at this speed.
		float	GetLocalSpeed() const { return m_bLocalCrashed ? 0.0f : m_Speed.GetSpeed(); }

		// Updates the speed of the local cycle by the keys of this frame.
		void	UpdateLocalSpeed(float fFrameTime, bool bAccel, bool bBrake);

		// The local cycle turns at vFloorPoint, the point under the cycle before the move of this frame.
		void	OnLocalTurn(const LTVector& vFloorPoint);

		// The local cycle moved from vFrom to vTo (object positions) and wanted to go to vWanted.
		// Returns true if the cycle crashed.
		bool	OnLocalMove(const LTVector& vFrom, const LTVector& vTo, const LTVector& vWanted);

		// Puts the cycle model and the trail head on the player after the move of this frame.
		void	OnLocalMoved();

		// The fire key uses the powerup of the local cycle.
		void	ActivatePowerup();
		uint8	GetLocalPowerup() const { return m_nLocalPowerup; }

	private :

		CLightCycleClientMgr();
		~CLightCycleClientMgr();

		struct Cyclist
		{
			HOBJECT				hObject;
			uint8				nColorId;
			CLightCycleTrail	Trail;
			bool				bLocal;
			bool				bCrashed;
		};

		Cyclist*	FindCyclist(HOBJECT hObj);
		void		RemoveCyclist(HOBJECT hObj);
		void		ClearCyclists();

		void		HandleAdd(ILTMessage_Read* pMsg);
		void		HandleCorner(ILTMessage_Read* pMsg);
		void		HandleDerez(ILTMessage_Read* pMsg);
		void		HandlePowerupShow(ILTMessage_Read* pMsg);
		void		HandlePowerupGive(ILTMessage_Read* pMsg);
		void		ClearPowerupFX();
		void		ShowRetailText(int nStringId);

		LTVector	GetLocalFloorPoint() const;
		void		StartLocalTrail();
		void		UpdateLocalModel();
		void		CreateLocalModel(const LIGHTCYCLE_COLOR* pColor);
		void		RemoveLocalModel();
		void		LocalCrash(const LTVector& vPoint);
		void		ShowRetryQuestion();
		void		SendPoint(uint8 nSubMsg, const LTVector& vPoint);

		void		CreateCanvas();
		void		Draw(ILTDrawPrim* pDraw);
		static void	DrawCanvas(HLOCALOBJ hObj, void* pUser);
		static void	OnRetryAnswer(LTBOOL bReturn, void* pData);
		static void	OnEndOfLine(LTBOOL bReturn, void* pData);

		std::vector<Cyclist*>	m_Cyclists;
		HOBJECT					m_hCanvas;

		// The cycle of the local player
		bool					m_bLocalOn;
		bool					m_bLocalTrailStarted;
		bool					m_bLocalCrashed;
		uint8					m_nLocalColorId;
		CLightCycleSpeed		m_Speed;
		LTVector				m_vLastFloorPoint;
		HOBJECT					m_hLocalModel;
		CLIENTFX_LINK			m_RiderFX;
		float					m_fRetryTime;
		bool					m_bRaceSkip;

		// Powerups: the pickup FX of each powerup object, and the powerup of the local cycle.
		struct PowerupFX
		{
			HOBJECT			hObject;
			CLIENTFX_LINK	Link;
		};
		std::vector<PowerupFX*>	m_PowerupFX;
		uint8					m_nLocalPowerup;
		bool					m_bLocalShield;
		CLIENTFX_LINK			m_ActiveFX;
		bool					m_bDebug;
};

#endif // __LIGHT_CYCLE_CLIENT_MGR_H__
