// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponPrankster.cpp
//
// PURPOSE : The client weapon of the Prankster Bit
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponPrankster.h"
#include "MsgIDs.h"

namespace
{
	// Retail 0x1001b810 accepts this projectile message and does nothing with it.
	const uint8 kRetailIgnoredPranksterMessage = 200;
}

CClientWeaponPrankster::CClientWeaponPrankster()
:	m_eBitState( kBit_Ready )
{
}

// Retail 0x1001b1d0 and 0x1001b810.
bool CClientWeaponPrankster::OnMessage( uint8 messageID, ILTMessage_Read *pMsg )
{
	if ( MID_PROJECTILE != messageID )
	{
		return CClientWeapon::OnMessage( messageID, pMsg );
	}

	uint8 nSubType = pMsg->Readuint8();
	if ( MPROJ_PRANKSTER_REMOVED == nSubType )
	{
		m_eBitState = kBit_Ready;
		SetVisible( true );
		return true;
	}
	if ( kRetailIgnoredPranksterMessage == nSubType )
	{
		return true;
	}

	pMsg->SeekTo( 0 );
	return CClientWeapon::OnMessage( messageID, pMsg );
}

// Retail 0x1001b230.
void CClientWeaponPrankster::Select()
{
	m_eBitState = kBit_Ready;
	CClientWeapon::Select();
}

// Retail 0x1001b4b0. After the fire key of the animation, the bit leaves the
// hand: the weapon fires once and hides. Until the server removes the bit,
// the weapon keeps its fire update and fires no other bit.
WeaponState CClientWeaponPrankster::UpdateModelState( bool bFire )
{
	WeaponState eRet = W_IDLE;

	if ( !bFire && kBit_Ready == m_eBitState )
	{
		UpdateNonFiring();
	}
	else
	{
		UpdateFiring();
	}

	if ( m_bFire )
	{
		if ( kBit_FireRequested == m_eBitState )
		{
			eRet = UpdateAmmoFromFire( m_pAmmo->eType != GADGET );
			m_eBitState = kBit_Flying;
			SetVisible( false );
		}
		m_bFire = false;
	}

	if ( m_bWeaponDeselected )
	{
		m_bWeaponDeselected = false;

		if ( m_cbDeselect )
		{
			m_cbDeselect( m_nWeaponId, m_pcbData );
			m_cbDeselect = 0;
			m_pcbData = 0;
		}

		Deactivate();
	}

	return eRet;
}

// Retail 0x1001b7c0. It does not call the base: the bit has no alternate fire.
void CClientWeaponPrankster::HandleFireKeyDownTransition()
{
	if ( kBit_Ready == m_eBitState )
	{
		m_eBitState = kBit_FireRequested;
	}
}

// Retail 0x1001b7e0.
void CClientWeaponPrankster::HandleFireKeyUpTransition()
{
	if ( kBit_Flying == m_eBitState )
	{
		SendDetonateMessage();
		m_eBitState = kBit_DetonateSent;
	}
}

// Retail 0x1001b980: the energy blocks only a new bit.
bool CClientWeaponPrankster::IsFireBlockedByEnergy() const
{
	if ( kBit_Ready != m_eBitState )
	{
		return false;
	}
	return CClientWeapon::IsFireBlockedByEnergy();
}

// Retail 0x1001b860 sends an object message to the player object. The port
// sends MID_PROJECTILE, which the server gives to the same player object.
void CClientWeaponPrankster::SendDetonateMessage()
{
	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_PROJECTILE );
	cMsg.Writeuint8( MPROJ_PRANKSTER_DETONATE );
	g_pLTClient->SendToServer( cMsg.Read(), MESSAGE_GUARANTEED );
}
