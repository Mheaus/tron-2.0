#include "StdAfx.h"
#include "TronPlayerColor.h"
#include "GameServerShell.h"
#include "ModelButeMgr.h"
#include "PlayerObj.h"
#include "ServerUtilities.h"
#include "WeaponMgr.h"

namespace
{
	enum DiscKind
	{
		kDisc_None,
		kDisc_Primitive,
		kDisc_Sequencer,
		kDisc_Cluster,
	};

	DiscKind GetDiscKind( int nAmmoId )
	{
		const AMMO* pAmmo = g_pWeaponMgr->GetAmmo( nAmmoId );
		if( !pAmmo ) return kDisc_None;
		if( !stricmp( pAmmo->szName, "DiscEnergy" )) return kDisc_Primitive;
		if( !stricmp( pAmmo->szName, "SequencerEnergy" )) return kDisc_Sequencer;
		if( !stricmp( pAmmo->szName, "ClusterEnergy" )) return kDisc_Cluster;
		return kDisc_None;
	}

	bool IsDerezGame()
	{
		const GameType eType = g_pGameServerShell->GetGameType();
		return eType == eGameTypeDeathmatch || eType == eGameTypeTeamDeathmatch;
	}

	bool IsDiscGame()
	{
		const GameType eType = g_pGameServerShell->GetGameType();
		return IsDerezGame() || eType == eGameTypeDiscArena || eType == eGameTypeDiscTournament;
	}

	CPlayerObj* GetDiscGamePlayer( HOBJECT hOwner )
	{
		if( !hOwner || !IsPlayer( hOwner ) || !IsDiscGame() ) return LTNULL;
		return dynamic_cast<CPlayerObj*>( g_pLTServer->HandleToObject( hOwner ));
	}
}

int TronPlayerDiscAmmo( HOBJECT hOwner, int nAmmoId )
{
	// Retail tables 0x1028a65c, 0x1028a67c and 0x1028a69c. The names of colour 0 of the last two do not exist in the data.
	static const char* const s_aColors[CModelButeMgr::kNumTronMPColors] = { "", "_Red", "_Green", "_Orange", "_Purple", "_White", "_Cyan", "_Yellow" };

	CPlayerObj* pPlayer = GetDiscGamePlayer( hOwner );
	if( !pPlayer ) return nAmmoId;
	const DiscKind eKind = GetDiscKind( nAmmoId );
	if( eKind == kDisc_None || ( eKind != kDisc_Primitive && !IsDerezGame() )) return nAmmoId;

	const char* pszBase = eKind == kDisc_Primitive ? "DiscEnergy" : ( eKind == kDisc_Sequencer ? "DMSequencerEnergy" : "DMClusterEnergy" );
	const std::string sName = std::string( pszBase ) + s_aColors[pPlayer->GetModelColor()];
	const AMMO* pAmmo = g_pWeaponMgr->GetAmmo( sName.c_str() );
	return pAmmo ? pAmmo->nId : nAmmoId;
}

int TronPlayerWeaponAmmo( HOBJECT hOwner, int nWeaponId, int nAmmoId )
{
	const WEAPON* pWeapon = GetDiscGamePlayer( hOwner ) ? g_pWeaponMgr->GetWeapon( nWeaponId ) : LTNULL;
	return pWeapon && GetDiscKind( pWeapon->nDefaultAmmoId ) != kDisc_None ? pWeapon->nDefaultAmmoId : nAmmoId;
}

const char* TronPlayerDiscSkin( HOBJECT hOwner, const WEAPON* pWeapon )
{
	CPlayerObj* pPlayer = GetDiscGamePlayer( hOwner );
	if( !pPlayer || !pWeapon || GetDiscKind( pWeapon->nDefaultAmmoId ) == kDisc_None ) return LTNULL;
	const CModelButeMgr::TronMPModel* pModel = g_pModelButeMgr->FindTronMPModel( pPlayer->GetModelId() );
	if( !pModel || pModel->aDiscSkins[pPlayer->GetModelColor()].empty() ) return LTNULL;
	return pModel->aDiscSkins[pPlayer->GetModelColor()].c_str();
}
