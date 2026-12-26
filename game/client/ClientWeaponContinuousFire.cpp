// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponContinuousFire.cpp
//
// PURPOSE : Tron weapons that fire while the fire key stays down.
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponContinuousFire.h"
#include "GameClientShell.h"
#include "PlayerStats.h"
#include "SFXMgr.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "SubroutineMgr.h"
#include "WeaponMgr.h"
#include "WeaponFXTypes.h"

namespace
{
	// Retail fires at each server update. An AI that the beam holds must get a hit more often
	// than its hold time of 0.5 s (CAIGoalSpecialDamage).
	const float kfShotInterval = 0.1f;

	// The energy cost goes to the server in parts of at least this size.
	const float kfEnergySendAmount = 0.5f;

	bool CharacterOnlyFilterFn( HOBJECT hTest, void *pUserData )
	{
		if ( hTest == g_pLTClient->GetClientObject() || hTest == g_pPlayerMgr->GetMoveMgr()->GetObject() )
		{
			return false;
		}
		return LTNULL != g_pGameClientShell->GetSFXMgr()->GetCharacterFX( hTest );
	}

	// The vector hit test of CClientWeapon finds a character only by its
	// client hit box, and a single player game has none. This test uses the
	// character models.
	HOBJECT FindCharacterOnPath( LTVector const &vFrom, LTVector const &vDir, float fRange )
	{
		IntersectQuery qInfo;
		IntersectInfo iInfo;
		qInfo.m_Flags = INTERSECT_OBJECTS | INTERSECT_HPOLY | IGNORE_NONSOLID;
		qInfo.m_From = vFrom;
		qInfo.m_To = vFrom + vDir * fRange;
		qInfo.m_FilterFn = CharacterOnlyFilterFn;
		qInfo.m_pUserData = LTNULL;
		if ( g_pLTClient->IntersectSegment( &qInfo, &iInfo ) && iInfo.m_hPoly == INVALID_HPOLY )
		{
			return iInfo.m_hObject;
		}
		return INVALID_HOBJECT;
	}

	bool IsContinuousFireTraceOn()
	{
		static const bool s_bOn = ( getenv( "LT_DEBUG_DAMAGE" ) != LTNULL );
		return s_bOn;
	}
}


CClientWeaponContinuousFireBase::CClientWeaponContinuousFireBase()
:	m_bContinuousFire( false ),
	m_bCancelFire( false ),
	m_fNextShotTime( 0.0f ),
	m_fLastShotTime( 0.0f ),
	m_fEnergyToSend( 0.0f )
{
}

bool CClientWeaponContinuousFireBase::HasEnoughEnergy() const
{
	return g_pPlayerStats->GetEnergy() > 0;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CClientWeaponContinuousFireBase::Fire()
//
//	PURPOSE:	The fire key of the animation fires the first shot. The
//				next shots come from Update while the fire key stays down.
//
// ----------------------------------------------------------------------- //

void CClientWeaponContinuousFireBase::Fire( bool bFire )
{
	if ( m_bContinuousFire )
	{
		return;
	}

	// Retail CSHELL 0x100188ae: a release before the first shot cancels that shot.
	if ( m_bCancelFire )
	{
		m_bCancelFire = false;
		return;
	}

	m_bContinuousFire = true;
	m_fEnergyToSend = 0.0f;

	// Retail CSHELL 0x10018890: the server needs the camera offset and an
	// accurate rotation while the beam fires. The hold test of the AI starts
	// its ray at the player position plus the camera offset.
	g_pPlayerMgr->StartServerAccurateRotation();
	g_pPlayerMgr->StartSendingCameraOffsetToServer();

	m_fLastShotTime = g_pLTClient->GetTime();
	m_fNextShotTime = m_fLastShotTime;

	if ( IsContinuousFireTraceOn() )
	{
		g_pLTClient->CPrint( "LTWPN continuous start weapon=%s cost=%.2f/s", m_pWeapon->szName, GetEnergyCost() );
	}

	FireContinuousShot();
}

// Retail CSHELL 0x100184d0.
void CClientWeaponContinuousFireBase::HandleFireKeyDownTransition()
{
	m_bCancelFire = false;
	CClientWeapon::HandleFireKeyDownTransition();
}

// Retail CSHELL 0x100184f0.
void CClientWeaponContinuousFireBase::HandleFireKeyUpTransition()
{
	if ( m_bContinuousFire )
	{
		StopContinuousFire();
	}
	else
	{
		m_bCancelFire = true;
	}
	CClientWeapon::HandleFireKeyUpTransition();
}

WeaponState CClientWeaponContinuousFireBase::Update( bool bFire, FireType eFireType )
{
	WeaponState eState = CClientWeapon::Update( bFire, eFireType );

	if ( !m_bContinuousFire )
	{
		return eState;
	}

	if ( !bFire || !HasEnoughEnergy() || m_bDisabled || m_bPaused )
	{
		StopContinuousFire();
		return eState;
	}

	DrainEnergy( GetEnergyCost() * g_pGameClientShell->GetFrameTime() );

	if ( g_pLTClient->GetTime() >= m_fNextShotTime )
	{
		FireContinuousShot();
	}

	return eState;
}

// Retail CSHELL 0x10018610 (vtables 0x101e1e30, PRod and Energy Claw). A release in the fire animation starts the post-fire
// animation at once (0x10018749), so a new press starts the beam again after it. The base class plays the fire animation to
// its end, and a press in that time gives no beam.
bool CClientWeaponContinuousFireBase::PlayFireAnimation( bool bResetAni )
{
	const uint32 dwAni = g_pLTClient->GetModelAnimation( m_hObject );
	const uint32 dwPreFireAni = GetPreFireAni();
	const uint32 dwFireAni = GetFireAni( m_eLastFireType );
	const uint32 dwPostFireAni = GetPostFireAni();
	const bool bDone = !!( g_pLTClient->GetModelPlaybackState( m_hObject ) & MS_PLAYDONE );

	uint32 dwNextAni = INVALID_MODEL_ANIM;
	if ( !IsFireAni( dwAni ) )
	{
		if ( bResetAni )
		{
			dwNextAni = INVALID_MODEL_ANIM != dwPreFireAni ? dwPreFireAni : ( INVALID_MODEL_ANIM != dwFireAni ? dwFireAni : dwPostFireAni );
		}
	}
	else if ( !bDone )
	{
		if ( bResetAni || INVALID_MODEL_ANIM == dwPostFireAni || !IsFireAni( dwAni, true ) )
		{
			return true;
		}
		dwNextAni = dwPostFireAni;
	}
	else if ( IsPreFireAni( dwAni ) )
	{
		dwNextAni = ( bResetAni && INVALID_MODEL_ANIM != dwFireAni ) ? dwFireAni : dwPostFireAni;
	}
	else if ( IsFireAni( dwAni, true ) )
	{
		dwNextAni = ( bResetAni && HasEnoughEnergy() ) ? dwFireAni : dwPostFireAni;
	}
	else if ( IsPostFireAni( dwAni ) && bResetAni && HasEnoughEnergy() )
	{
		dwNextAni = dwPreFireAni;
	}

	if ( INVALID_MODEL_ANIM == dwNextAni )
	{
		DoSpecialEndFire();
		return false;
	}
	PlayAnimation( dwNextAni, true, 1.0f );
	return true;
}

void CClientWeaponContinuousFireBase::ClearFiring()
{
	StopContinuousFire();
	CClientWeapon::ClearFiring();
}

void CClientWeaponContinuousFireBase::StopContinuousFire()
{
	if ( !m_bContinuousFire )
	{
		return;
	}

	m_bContinuousFire = false;
	g_pPlayerMgr->EndServerAccurateRotation();
	g_pPlayerMgr->EndSendingCameraOffsetToServer();
	UseEnergy( m_fEnergyToSend );
	m_fEnergyToSend = 0.0f;
	SendContinuousFireRelease();

	if ( IsContinuousFireTraceOn() )
	{
		g_pLTClient->CPrint( "LTWPN continuous stop weapon=%s", m_pWeapon ? m_pWeapon->szName : "" );
	}
}

// Retail sends message 140 to its server fire helper. The port fires from the
// client, so the player object gets the release and tells the damaged AIs.
void CClientWeaponContinuousFireBase::SendContinuousFireRelease()
{
	if ( !m_pAmmo || m_pAmmo->eProgDamageType == DT_UNSPECIFIED )
	{
		return;
	}

	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_OBJECT_MESSAGE );
	cMsg.WriteObject( g_pLTClient->GetClientObject() );
	cMsg.Writeuint32( MID_CONTINUOUS_FIRE_RELEASE );
	cMsg.Writeuint8( (uint8)m_pAmmo->eProgDamageType );
	g_pLTClient->SendToServer( cMsg.Read(), MESSAGE_GUARANTEED );
}

void CClientWeaponContinuousFireBase::DrainEnergy( float fAmount )
{
	m_fEnergyToSend += fAmount;
	if ( m_fEnergyToSend >= kfEnergySendAmount )
	{
		UseEnergy( m_fEnergyToSend );
		m_fEnergyToSend = 0.0f;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CClientWeaponContinuousFireBase::FireContinuousShot()
//
//	PURPOSE:	Retail CContinuousFireHelper (OBJECT.LTO 0x10160440,
//				0x10160740) fires the weapon again at each server update.
//				Each hit renews a progressive damage of ProgDamageDuration
//				and does not add to it, so the target takes ProgDamage per
//				second while the beam stays on it.
//
// ----------------------------------------------------------------------- //

void CClientWeaponContinuousFireBase::FireContinuousShot()
{
	LTVector vU, vR, vF, vFirePos;
	if ( !GetFireVectors( &vU, &vR, &vF, &vFirePos ) )
	{
		m_fNextShotTime = g_pLTClient->GetTime() + kfShotInterval;
		return;
	}

	m_wIgnoreFX = WFX_FIRESOUND | WFX_ALTFIRESND | WFX_SILENCED;

	LTVector vObjectImpactPos( 0.0f, 0.0f, 0.0f );
	HOBJECT hObjectImpact = INVALID_HOBJECT;
	ClientFire( vF, vFirePos, &vObjectImpactPos, &hObjectImpact );
	SendFireMessage( true, 0.0f, vFirePos, vF, vObjectImpactPos, hObjectImpact );

	const float fTime = g_pLTClient->GetTime();
	if ( INVALID_HOBJECT == hObjectImpact )
	{
		hObjectImpact = FindCharacterOnPath( vFirePos, vF, GetVectorRange() );
	}
	const bool bHitCharacter = ( INVALID_HOBJECT != hObjectImpact ) &&
		g_pGameClientShell->GetSFXMgr()->GetCharacterFX( hObjectImpact );

	const float fShotTime = fTime - m_fLastShotTime;
	m_fLastShotTime = fTime;
	m_fNextShotTime = fTime + kfShotInterval;

	if ( IsContinuousFireTraceOn() )
	{
		g_pLTClient->CPrint( "LTWPN continuous shot hit=%d next=%.2f", bHitCharacter ? 1 : 0, m_fNextShotTime - fTime );
	}

	OnContinuousShot( bHitCharacter ? hObjectImpact : INVALID_HOBJECT, fShotTime );
}

WeaponState CClientWeaponEnergyClaw::Update( bool bFire, FireType eFireType )
{
	UpdateInRangeFX();
	return CClientWeaponContinuousFireBase::Update( bFire, eFireType );
}

void CClientWeaponEnergyClaw::UpdateInRangeFX()
{
	if ( !g_pSubroutineMgr || !m_bVisible )
	{
		return;
	}
	const int nFX = (int)g_pSubroutineMgr->GetInstalledSubroutineValue( "Energy_claw", "InRangePVAttachFX", -1.0f );
	if ( nFX < 0 || nFX >= WM_MAX_PV_ATTACH_CLIENTFX )
	{
		return;
	}
	if ( m_nInRangeFX >= 0 && m_nInRangeFX != nFX )
	{
		SetPVAttachClientFXVisible( m_nInRangeFX, true );
	}
	m_nInRangeFX = nFX;

	bool bInRange = false;
	LTVector vU, vR, vF, vPos;
	if ( GetFireVectors( &vU, &vR, &vF, &vPos ) )
	{
		const float fRange = g_pSubroutineMgr->GetInstalledSubroutineValue( "Energy_claw", "Range", GetVectorRange() );
		const HOBJECT hTarget = FindCharacterOnPath( vPos, vF, fRange );
		bInRange = ( INVALID_HOBJECT != hTarget ) && g_pGameClientShell->GetSFXMgr()->GetCharacterFX( hTarget );
	}
	SetPVAttachClientFXVisible( nFX, bInRange );
}

void CClientWeaponEnergyClaw::SetPVAttachClientFXVisible( int nFX, bool bVisible )
{
	CLIENTFX_LINK &link = m_PVAttachClientFX[ nFX ];
	if ( !link.IsValid() || link.GetInstance()->m_bShow == bVisible )
	{
		return;
	}
	if ( bVisible )
	{
		link.GetInstance()->Show();
	}
	else
	{
		link.GetInstance()->Hide();
	}
	if ( IsContinuousFireTraceOn() )
	{
		g_pLTClient->CPrint( "LTWPN claw in-range fx %d visible=%d", nFX, bVisible ? 1 : 0 );
	}
}

void CClientWeaponEnergyClaw::OnContinuousShot( HOBJECT hObjectImpact, float fShotTime )
{
	if ( INVALID_HOBJECT == hObjectImpact || !g_pSubroutineMgr )
	{
		return;
	}

	// The time since the last shot, so the gain follows the drain.
	const float fRecharge = g_pSubroutineMgr->GetInstalledSubroutineValue( "Energy_claw", "RechargeRate", 0.0f );
	const float fGain = ( GetEnergyCost() + fRecharge ) * LTMIN( fShotTime, 1.0f );
	UseEnergy( -fGain );
}
