// ----------------------------------------------------------------------- //
//
// MODULE  : TronTargetMgr.cpp
//
// PURPOSE : Implementation of class to handle tracking whjat the player is aimed at.
//			 Derived from TargetMgr.cpp
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientRes.h"
#include "TronTargetMgr.h"
#include "TronPlayerMgr.h"
#include "GameClientShell.h"
#include "CharacterFX.h"
#include "BodyFX.h"
#include "PickupItemFX.h"
#include "PlayerMgr.h"
#include "VarTrack.h"
#include "ActivateObjectFX.h"

extern VarTrack g_vtActivationDistance;

static VarTrack s_vtActivationDistanceLong;

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::CTronTargetMgr
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CTronTargetMgr::CTronTargetMgr() : CTargetMgr()
{
	m_hQueriedTarget = LTNULL;
	m_hDownloadTarget = LTNULL;
	m_nDownloadProp = 0;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::~CTronTargetMgr
//
//	PURPOSE:	Destructor
//
// ----------------------------------------------------------------------- //

CTronTargetMgr::~CTronTargetMgr()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::Update
//
//	PURPOSE:	See what the crosshair is pointed at this frame
//
// ----------------------------------------------------------------------- //
void CTronTargetMgr::Update()
{
	if (m_bFirstUpdate)
	{
		FirstUpdate();
		m_bFirstUpdate = false;
	}

	static const bool s_bDebugPosition = getenv("LT_DEBUG_TARGET") != nullptr;
	static float s_fNextPositionTrace = 0.0f;
	if (s_bDebugPosition && g_pLTClient->GetTime() >= s_fNextPositionTrace)
	{
		s_fNextPositionTrace = g_pLTClient->GetTime() + 1.0f;
		LTVector vCamPos;
		LTRotation rCamRot;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &vCamPos);
		g_pLTClient->GetObjectRotation(g_pPlayerMgr->GetCamera(), &rCamRot);
		LTVector vForward = rCamRot.Forward();
		g_pLTClient->CPrint("LTPOS pos=(%.0f %.0f %.0f) forward=(%.2f %.2f %.2f)", VEC_EXPAND(vCamPos), VEC_EXPAND(vForward));
		CSpecialFXList* pChars = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		for (int i = 0; pChars && i < pChars->GetSize(); ++i)
		{
			CCharacterFX* pChar = (CCharacterFX*)(*pChars)[i];
			if (!pChar || pChar->m_cs.bIsPlayer) continue;
			LTVector vCharPos;
			g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vCharPos);
			if ((vCharPos - vCamPos).Mag() < 1500.0f)
				g_pLTClient->CPrint("LTCHAR pos=(%.0f %.0f %.0f) dead=%d", VEC_EXPAND(vCharPos), (int)pChar->IsPlayerDead());
		}
	}

	if (m_hLockedTarget && m_hTarget == m_hLockedTarget)
	{

		// are we transferring energy?
		if (g_pTronPlayerMgr->IsTransferringEnergy())
		{
			// don't change anything.
			SetTargetStringID(IDS_TRANSFERRING_ENERGY);
			return;
		}

		//are we disabling a GadgetTarget?
		if (g_pPlayerMgr->IsDisabling())
		{
			SetGadgetTarget( true );
			return;
		}

		//are we searching something?
		if (g_pPlayerMgr->IsSearching())
		{
			m_bSearchTarget = true;
			SetTargetStringID(IDS_TARGET_SEARCHING);
			return;
		}
	}

	//clear our targeting info
	m_hTarget = NULL;
	m_fTargetRange = 10000.0f;
	m_fActivationRange = g_vtActivationDistance.GetFloat();
	m_szString[0] = 0;
	m_szDebugString[0] = 0;
	m_nString = 0;

	m_ActivationData.Init();

	m_bEnergyRequired = false;
	m_nEnergyRequired = 0;

	m_bSearchTarget = false;
	m_bMoveTarget = false;
	m_bCanActivate = true;

	//see what we've looking at
	float fDistAway = 10000.0f;
	CheckForIntersect(fDistAway);
	if (!m_hTarget) //nothing to see here
	{
		m_hQueriedTarget = LTNULL;
		m_hDownloadTarget = LTNULL;
		return;
	}
	m_fTargetRange = fDistAway;


	//if its a body's hitbox, check the body instead
	CBodyFX* pBody = g_pGameClientShell->GetSFXMgr()->GetBodyFromHitBox(m_hTarget);
	if (pBody)
	{
		m_hTarget = pBody->GetServerObj();
		m_ActivationData.m_hTarget = m_hTarget;
		if (!m_hTarget) return;
	}

	// The ray hits the hitbox of a character. The user flags are on the character.
	CCharacterFX* pHitCharacter = g_pGameClientShell->GetSFXMgr()->GetCharacterFromHitBox(m_hTarget);
	if (pHitCharacter)
	{
		m_hTarget = pHitCharacter->GetServerObj();
		m_ActivationData.m_hTarget = m_hTarget;
		if (!m_hTarget) return;
	}


	uint32 dwUserFlags = 0;
    g_pCommonLT->GetObjectFlags(m_hTarget, OFT_User, dwUserFlags);

	if (!s_vtActivationDistanceLong.IsInitted())
		s_vtActivationDistanceLong.Init(g_pLTClient, "ActivationDistanceLong", LTNULL, 200.0f);
	if ((dwUserFlags & USRFLG_CAN_ACTIVATE) && (dwUserFlags & USRFLG_LONG_ACTIVATION))
		m_fActivationRange = s_vtActivationDistanceLong.GetFloat();

	static const bool s_bDebugTarget = getenv("LT_DEBUG_TARGET") != nullptr;
	static HOBJECT s_hLastTarget = LTNULL;
	if (s_bDebugTarget && m_hTarget != s_hLastTarget)
	{
		s_hLastTarget = m_hTarget;
		uint32 nType = 0;
		g_pCommonLT->GetObjectType(m_hTarget, &nType);
		g_pLTClient->CPrint("LTTARGET obj=%p type=%u user=0x%08x dist=%.1f activate=%.1f", (void*)m_hTarget, nType, dwUserFlags, fDistAway, m_fActivationRange);
	}

	//special case handling for bodies
	if (pBody)
	{
		LTRotation	rCamRot;
		LTVector	vTargetPos, vCamPos, vDir, vCamR;

		HLOCALOBJ	hCamera = g_pPlayerMgr->GetCamera();

		g_pLTClient->GetObjectRotation( hCamera, &rCamRot );
		vCamR = rCamRot.Right();

		g_pLTClient->GetObjectPos( hCamera, &vCamPos );
		g_pLTClient->GetObjectPos( m_hTarget, &vTargetPos );
		

		vDir = vTargetPos - vCamPos;

		// See if we are looking at the target...

		vDir.Normalize();
		LTFLOAT	fCamAngle = vDir.Dot( vCamR );

		bool bCanSearch = !!(dwUserFlags & USRFLG_CAN_SEARCH);
		bool bCanMove = (pBody->CanBeCarried() && g_pPlayerMgr->CanDropCarriedObject());
		bool bCanRevive = pBody->CanBeRevived();

		if (bCanSearch && bCanMove)
		{
			if (fCamAngle > 0)
			{
				// we can search this body
				if (fDistAway <= m_fActivationRange)
				{
					m_bSearchTarget = true;
					m_ActivationData.m_nType = MID_ACTIVATE_SEARCH;
					SetTargetStringID(IDS_TARGET_SEARCH);
					return;
				}
			}
			else
			{
				// we can move this body
				if (fDistAway <= m_fActivationRange)
				{
					m_bMoveTarget = true;
					m_ActivationData.m_nType = MID_ACTIVATE_MOVE;
					SetTargetStringID(IDS_TARGET_MOVE);
					return;
				}
			}
		}
		else if (bCanSearch && fDistAway <= m_fActivationRange)
		{
			// we can search this body
			m_bSearchTarget = true;
			m_ActivationData.m_nType = MID_ACTIVATE_SEARCH;
			SetTargetStringID(IDS_TARGET_SEARCH);
			return;
		}
		else if (bCanMove && fDistAway <= m_fActivationRange)
		{
			// we can move this body
			m_bMoveTarget = true;
			m_ActivationData.m_nType = MID_ACTIVATE_MOVE;
			SetTargetStringID(IDS_TARGET_MOVE);
			return;
		}
		else if( bCanRevive && fDistAway <= m_fActivationRange )
		{
			// we can revive this body
			m_ActivationData.m_nType = MID_ACTIVATE_REVIVE;
			SetTargetStringID(IDS_TARGET_REVIVE);
			return;
		}
		else
		{
			SetTargetStringID(0);
			return;
		}

	}

	// is this a gadget target
	// Tron has no gadgets. The Tron PSet user flags use the bits of the NOLF2 gadget flags,
	// so a gadget test here hid the prompt of a target that asks for PSets (the SecRezzer).


	//are we aiming at a person?
	if (dwUserFlags & USRFLG_CHARACTER)
	{
		CCharacterFX* const pFX = (CCharacterFX*)g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_CHARACTER_ID, m_hTarget);

		//display debug info if we have any 
		if( pFX && pFX->GetInfoString() && *pFX->GetInfoString() )
		{
			SAFE_STRCPY(m_szDebugString,pFX->GetInfoString());			
		}
		else
		{
			m_szDebugString[0] = '\0';
		}

		// is this a person we can talk to?
		if ((dwUserFlags & USRFLG_CAN_ACTIVATE) && fDistAway <= m_fActivationRange)
		{
			SetTargetStringID(IDS_TARGET_TALK);
			return;
		}

	
		WEAPON const* pWeaponData = g_pWeaponMgr->GetWeapon(g_pPlayerStats->GetCurrentWeapon());
		if (pWeaponData)
		{
			// warn the player if we have a dangerous weapon and are pointing at a friend...
			if (pWeaponData->bLooksDangerous && pFX && pFX->m_cs.eCrosshairCharacterClass != BAD)
			{
				if (fDistAway <= (LTFLOAT) pWeaponData->nRange)
				{
					SetTargetStringID(IDS_TARGET_INNOCENT);
					return;
				}
			}


		}
	}
/*	Don't allow SEARCHING in Tron
	//is this a searchable object?
	if (dwUserFlags & USRFLG_CAN_SEARCH && (fDistAway <= m_fActivationRange))
	{
		m_bSearchTarget = true;
		m_ActivationData.m_nType = MID_ACTIVATE_SEARCH;
		SetTargetStringID(IDS_TARGET_SEARCH);
		return;

	}
*/
	//can we pick up or activate it?
	if (dwUserFlags & USRFLG_CAN_ACTIVATE && (fDistAway <= m_fActivationRange))
	{

		CPickupItemFX* const pFX = (CPickupItemFX*)g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_PICKUPITEM_ID, m_hTarget);
		if (pFX)
			SetTargetStringID(IDS_TARGET_TAKE);
		else
		{
			if (dwUserFlags & USRFLG_REQUIRES_ENERGY)
			{
				// This object requires energy! Send a message off to find out how much it needs
				CAutoMessage cMsg;
				cMsg.Writeuint8(MID_OBJECT_MESSAGE);
				cMsg.WriteObject(m_hTarget);
				cMsg.Writeuint32(MID_QUERY_TARGET_PROPERTIES);
				cMsg.Writeuint8(1);
				cMsg.Writeuint8(TARGET_PROP_ENERGY_REQUIRED);
				g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
				SetTargetStringID(IDS_TRANSFER_ENERGY);
			}
			else if (!SetDownloadTarget() && !SetActivateTypeTarget())
			{
				SetTargetStringID(IDS_TARGET_USE);
			}
		}
		return;
	}


	//we can't do anything with out target
	SetTargetStringID(0);
	return;

}



// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::HandleTargetPropertiesMessage
//
//	PURPOSE:	Special handler that processes additional information
//				about an object under the crosshair
//
// ----------------------------------------------------------------------- //
void CTronTargetMgr::HandleTargetPropertiesMessage(ILTMessage_Read *pMsg)
{
	// discard props if the crosshair is not over anything anymore
	if (!m_hTarget)
		return;

	HOBJECT hObj = pMsg->ReadObject();

	if (!hObj)
		return;

	// see if this is still a legitimate target object.
	if (hObj != m_hTarget)
		return;

	// if it is, then see what useful information we can grab from it
	uint8 nProps = pMsg->Readuint8();

	// The server writes all the properties in one sub-message, with one size before them.
	pMsg->Readuint16();

	for (int i = 0; i < nProps; i++)
	{
		uint8 iProp = pMsg->Readuint8();

		switch(iProp)
		{
		case TARGET_PROP_ENERGY_REQUIRED:
			{
				m_bEnergyRequired = true;
				m_nEnergyRequired = pMsg->Readuint32();
				// Note that we don't need to queue an update to the crosshair because it
				// automatically updates every frame
				break;
			}

		case TARGET_PROP_DOWNLOAD_ENERGY:
		case TARGET_PROP_DOWNLOAD_HEALTH:
			{
				m_hDownloadTarget = hObj;
				m_nDownloadProp = iProp;
				pMsg->Readuint32();
				break;
			}

		default:
			{
				break;
			}
		}
	}
}
/*
Andy
let the playermgr lock the target when a transfer starts
let the crosshair know when a a transfer starts

	IDS_REQUIRES_ENERGY				"Requires %d energy"
	IDS_INSUFFICIENT_ENERGY			"You do not have enough energy to complete this transfer."
	IDS_TRANSFER_ENERGY_SUCCESS		"Energy transfer successful."

*/

// Shows the retail patch prompt: "Download Energy", or "Downloading Energy" while F is held.
// The first time the crosshair meets a target, asks the server whether the target is a patch.
bool CTronTargetMgr::SetDownloadTarget()
{
	// Forget the old target: the server can remove a patch, and its handle then goes stale.
	if (m_hTarget != m_hQueriedTarget)
	{
		m_hQueriedTarget = m_hTarget;
		m_hDownloadTarget = LTNULL;
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_OBJECT_MESSAGE);
		cMsg.WriteObject(m_hTarget);
		cMsg.Writeuint32(MID_QUERY_TARGET_PROPERTIES);
		cMsg.Writeuint8(0);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	}

	if (!m_hDownloadTarget || m_hTarget != m_hDownloadTarget)
		return false;

	const bool bHeld = !!g_pLTClient->IsCommandOn(COMMAND_ID_ACTIVATE);
	if (m_nDownloadProp == TARGET_PROP_DOWNLOAD_HEALTH)
		SetTargetStringID(bHeld ? IDS_DOWNLOADING_HEALTH : IDS_DOWNLOAD_HEALTH);
	else
		SetTargetStringID(bHeld ? IDS_DOWNLOADING_ENERGY : IDS_DOWNLOAD_ENERGY);
	return true;
}

// Shows the string of the retail activate type of the target (ActivateTypes.txt), as CTargetMgr does.
// Returns false if the target has no activate type with a string for its state.
bool CTronTargetMgr::SetActivateTypeTarget()
{
	CActivateObjectHandler::ActivateObjList::const_iterator iter = CActivateObjectHandler::GetActivateObjectList().begin();
	for (; iter != CActivateObjectHandler::GetActivateObjectList().end(); ++iter)
	{
		CActivateObjectHandler *pActivateObj = *iter;
		if (pActivateObj->GetHOBJECT() != m_hTarget)
			continue;

		ACTIVATETYPE *pType = g_pActivateTypeMgr->GetActivateType(pActivateObj->m_nId);
		if (!pType)
			return false;

		uint32 dwStringID = pType->dwStateID[pActivateObj->m_eState];
		if (dwStringID == (uint32)-1)
			return false;

		m_bCanActivate = !pActivateObj->m_bDisabled;
		SetTargetStringID((uint16)dwStringID);
		return true;
	}
	return false;
}
