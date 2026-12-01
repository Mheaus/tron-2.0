#include "StdAfx.h"
#include "ProjectileBall.h"
#include "FXButeMgr.h"
#include "WeaponFireInfo.h"
#include "Weapon.h"
#include "SubroutineButes.h"


BEGIN_CLASS(CProjectileBall)
END_CLASS_DEFAULT_FLAGS(CProjectileBall, CGrenade, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CCorrupticDims)
END_CLASS_DEFAULT_FLAGS(CCorrupticDims, CProjectile, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CProjectileBallLauncher)
END_CLASS_DEFAULT_FLAGS(CProjectileBallLauncher, CCorrupticDims, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CProjectileDrunkenDims)
END_CLASS_DEFAULT_FLAGS(CProjectileDrunkenDims, CCorrupticDims, NULL, NULL, CF_HIDDEN)

static PROJECTILECLASSDATA* GetProjectileClassData( AMMO const* pAmmo )
{
	if( !pAmmo || !pAmmo->pProjectileFX )
		return LTNULL;
	return pAmmo->pProjectileFX->pClassData;
}

LTBOOL CProjectileBall::Setup( CWeapon const* pWeapon, WeaponFireInfo const& info )
{
	if( !CGrenade::Setup( pWeapon, info ))
		return LTFALSE;

	// The proximity bomb mode of the retail ball is not done: the ball always acts as a grenade.
	if( !dynamic_cast< BALLCLASSDATA* >( GetProjectileClassData( m_pAmmoData )))
	{
		g_pLTServer->CPrint( "CProjectileBall: projectile %s has no BALLCLASSDATA", m_pAmmoData->pProjectileFX->szName );
	}
	return LTTRUE;
}

CCorrupticDims::CCorrupticDims()
:	m_vLinePos( 0.0f, 0.0f, 0.0f ),
	m_vLineDir( 0.0f, 0.0f, 1.0f ),
	m_vOffset( 0.0f, 0.0f, 0.0f ),
	m_fLastUpdateTime( 0.0f ),
	m_fRandomnessMultiplier( 1.0f )
{
}

CORRUPTICDIMSCLASSDATA const* CCorrupticDims::GetClassData() const
{
	return dynamic_cast< CORRUPTICDIMSCLASSDATA const* >( GetProjectileClassData( m_pAmmoData ));
}

LTBOOL CCorrupticDims::Setup( CWeapon const* pWeapon, WeaponFireInfo const& info )
{
	if( !CProjectile::Setup( pWeapon, info ))
		return LTFALSE;

	if( !GetClassData() )
	{
		g_pLTServer->CPrint( "CCorrupticDims: projectile %s has no CorrupticDimsClassData, it flies straight",
			m_pAmmoData->pProjectileFX->szName );
	}

	g_pLTServer->GetObjectPos( m_hObject, &m_vLinePos );
	m_vLineDir = m_vDir;
	m_vOffset.Init();
	m_fLastUpdateTime = g_pLTServer->GetTime();
	m_hTarget = info.hTestObj;

	char const* pszSubroutine = pWeapon ? pWeapon->GetWeaponData()->szSubroutineNeeded : LTNULL;
	if( kSubroutineVersionNone != info.nSubroutineVersion && pszSubroutine && pszSubroutine[0] )
	{
		GetSubroutineVersionFloat( pszSubroutine, "RandomnessMultiplier", info.nSubroutineVersion, info.bSubroutineCorrupt, m_fRandomnessMultiplier );
		GetSubroutineVersionFloat( pszSubroutine, "ExplosionDamageMultiplier", info.nSubroutineVersion, info.bSubroutineCorrupt, m_fExplosionDamageMultiplier );
	}
	return LTTRUE;
}

uint32 CCorrupticDims::EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData )
{
	if( messageID == MID_UPDATE && m_bSetup && !m_bObjectRemoved )
	{
		UpdateFlight();
	}
	return CProjectile::EngineMessageFn( messageID, pData, fData );
}

void CCorrupticDims::UpdateFlight()
{
	CORRUPTICDIMSCLASSDATA const* pData = GetClassData();
	if( !pData )
		return;

	const LTFLOAT fTime = g_pLTServer->GetTime();
	const LTFLOAT fDelta = fTime - m_fLastUpdateTime;
	if( fDelta <= 0.0f )
		return;
	m_fLastUpdateTime = fTime;

	if( pData->bHoming && m_hTarget )
	{
		LTVector vTargetPos;
		g_pLTServer->GetObjectPos( m_hTarget, &vTargetPos );
		LTVector vWant = vTargetPos - m_vLinePos;
		if( vWant.MagSqr() > MATH_EPSILON )
		{
			vWant.Normalize();
			const LTFLOAT fCos = LTCLAMP( m_vLineDir.Dot( vWant ), -1.0f, 1.0f );
			const LTFLOAT fAngle = (LTFLOAT)acos( fCos );
			const LTFLOAT fMaxTurn = pData->fTurnRate * fDelta;
			if( fAngle <= fMaxTurn )
			{
				m_vLineDir = vWant;
			}
			else
			{
				LTVector vSide = vWant - m_vLineDir * fCos;
				if( vSide.MagSqr() > MATH_EPSILON )
				{
					vSide.Normalize();
					m_vLineDir = m_vLineDir * (LTFLOAT)cos( fMaxTurn ) + vSide * (LTFLOAT)sin( fMaxTurn );
					m_vLineDir.Normalize();
				}
			}
		}
	}

	m_vLinePos += m_vLineDir * ( m_fVelocity * fDelta );

	LTFLOAT fRamp = 1.0f;
	if( pData->fRandomnessRampUpTime > 0.0f )
	{
		fRamp = LTMIN( 1.0f, ( fTime - m_fStartTime ) / pData->fRandomnessRampUpTime );
	}

	if( GetRandom( 0.0f, 1.0f ) < pData->fRandomness * m_fRandomnessMultiplier * fRamp )
	{
		LTVector vRight = LTVector( 0.0f, 1.0f, 0.0f ).Cross( m_vLineDir );
		if( vRight.MagSqr() < MATH_EPSILON )
		{
			vRight.Init( 1.0f, 0.0f, 0.0f );
		}
		vRight.Normalize();
		LTVector vUp = m_vLineDir.Cross( vRight );
		const LTFLOAT fHorizontal = pData->fHorizontalFactor * m_fRandomnessMultiplier;
		const LTFLOAT fVertical = pData->fVerticalFactor * m_fRandomnessMultiplier;
		m_vOffset = vRight * ( GetRandom( -fHorizontal, fHorizontal ) * fRamp ) +
					vUp * ( GetRandom( -fVertical, fVertical ) * fRamp );
	}

	LTVector vPos;
	g_pLTServer->GetObjectPos( m_hObject, &vPos );
	LTVector vVel = ( m_vLinePos + m_vOffset - vPos ) / fDelta;
	g_pPhysicsLT->SetVelocity( m_hObject, &vVel );

	m_vDir = m_vLineDir;
	LTRotation rRot( m_vLineDir, LTVector( 0.0f, 1.0f, 0.0f ));
	g_pLTServer->SetObjectRotation( m_hObject, &rRot );
}

void CCorrupticDims::Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags )
{
	CProjectile::Save( pMsg, dwSaveFlags );

	SAVE_VECTOR( m_vLinePos );
	SAVE_VECTOR( m_vLineDir );
	SAVE_VECTOR( m_vOffset );
	SAVE_TIME( m_fLastUpdateTime );
	SAVE_HOBJECT( m_hTarget );
}

void CCorrupticDims::Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags )
{
	CProjectile::Load( pMsg, dwLoadFlags );

	LOAD_VECTOR( m_vLinePos );
	LOAD_VECTOR( m_vLineDir );
	LOAD_VECTOR( m_vOffset );
	LOAD_TIME( m_fLastUpdateTime );
	LOAD_HOBJECT( m_hTarget );
}
