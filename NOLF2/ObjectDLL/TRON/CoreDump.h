/****************************************************************************
;
;	MODULE:			CoreDump.h
;
;	PURPOSE:		Core Dump object class for TRON
;
;	HISTORY:		03/22/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2001, Monolith Productions, Inc.
;
****************************************************************************/


#ifndef _COREDUMP_H_
#define _COREDUMP_H_

#include "GameBase.h"
#include "GeneralInventory.h"
#include "ActivateTypeMgr.h"

// The core dump that a dead program leaves, as the retail object.lto does it:
// - a looping ribbon effect that fades and goes away after 29.9 seconds,
// - a tetra model with one visible piece for each item (up to 3),
// - the whole object goes away after 50 seconds,
// - the player activates it to get its energy and hit points.
// The energy decays by 1 unit each second, and the hit points decay with it.
class CoreDump : public GameBase
{
	public :

		CoreDump();
		~CoreDump();

		void SetInventory(GEN_INVENTORY_LIST& lst) { m_lstInventory = lst; }
		void Init(float fEnergy, float fHitPoints);

	protected :

        virtual uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

        void Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags);
        void Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags);
		void LoadOldFormat(ILTMessage_Read *pMsg, float fTotalEnergy);
		void HandleActivate(HOBJECT hSender);

		void InitialUpdate();
		void Update();
		void Show();
		void CreateRibbons();
		void CreateTetras();
		void RemoveRibbons();
		void UpdateTetraColor(float fTime);
		void Destroy();
		int  GetNumItems() const;

		float m_fTotalEnergy;
		float m_fCurrentEnergy;
		float m_fTotalHitPoints;
		float m_fCurrentHitPoints;

		float m_fRibbonsEndTime;
		float m_fTetrasEndTime;
		float m_fShowTime;

		LTObjRef m_hRibbons;
		LTObjRef m_hTetras;

		GEN_INVENTORY_LIST		m_lstInventory;	// General inventory items (see GeneralInventory.h)
		CActivateTypeHandler	m_ActivateTypeHandler;
};

#endif // _COREDUMP_H_
