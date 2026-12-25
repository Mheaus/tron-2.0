#include "Stdafx.h"
#include "TestBot.h"
#include "WeaponMgr.h"
#include "SubroutineMgr.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

// The power block mode of the fights (fight block, block on). Retail Shield_prism: a held block that stops a disc sends
// the disc along the view of the player at 2000, and the first character that it touches takes DamageMin..DamageMax
// (alpha 30..45, beta 50..70, gold 150..200). The block stops only the damage types Disc, Sequencer, Cluster, EnemyDisc
// and ClusterAutoBurst (OBJECT.LTO 0x10063ed0), from the front half of the view. So:
// - a block aims at the thrower of the disc, with the lead of its walk, if the block kills it or it is a shield IC;
// - while one block kills the target, the bot holds the block and does not throw: a thrown disc leaves the hand without
//   a block until it comes back;
// - a far shield IC blocks the disc of the player, but not a deflected disc: the bot keeps the disc and blocks. If the shield
//   IC does not throw for 8 s, the fight takes the shield weapon against it again;
// - the block is held only against a weapon whose damage type the block stops.
namespace
{
	const float kPowerDeflectSpeed	= 2000.0f;	// retail Shield_prism Velocity, all builds
	const float kPowerWait			= 4.0f;		// the longest wait in the block for a throw of the target
	const float kShieldWait			= 8.0f;		// the longest wait in the block for a throw of a shield IC
	const float kPowerFrontAngle	= 1.4f;		// 80 degrees: the block stops a disc only from the front half (90)
	const float kIncomingTime		= 1.0f;		// a disc that reaches the player within this time

	std::string BlockFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool IsBlockableDamage(DamageType eType)
	{
		switch ((int)eType)
		{
			case 37: case 38: case 39: case 48: case 50:
				return true;
			default:
				return false;
		}
	}
}

float CTestBot::PowerBlockDamage() const
{
	const PlayerSubroutine* pPrism = g_pSubroutineMgr ? g_pSubroutineMgr->FindInstalledSubroutine("Shield_prism") : LTNULL;
	if (!pPrism || !pPrism->bActive) return 0.0f;
	return g_pSubroutineMgr->GetInstalledSubroutineValue("Shield_prism", "DamageMin", 0.0f);
}

bool CTestBot::IsBlockableThreat(const ThreatInfo& t) const
{
	if (t.nClass != kWeaponDisc) return false;
	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(t.sWeapon.c_str());
	const AMMO* pAmmo = pWeapon ? g_pWeaponMgr->GetAmmo(pWeapon->nDefaultAmmoId) : LTNULL;
	return pAmmo && IsBlockableDamage(pAmmo->eInstDamageType);
}

bool CTestBot::PowerBlockKills(const ThreatInfo& t) const
{
	float fDamage = PowerBlockDamage();
	return fDamage > 0.0f && t.fHealth > 0.0f && fDamage >= t.fHealth && IsBlockableThreat(t);
}

bool CTestBot::PowerBlockKeepsDisc(const std::string& sId, const ThreatInfo* pTarget)
{
	if (!m_Fight.bBlockMode || !pTarget || !IsShieldIC(*pTarget) || !IsBlockableThreat(*pTarget) || PowerBlockDamage() <= 0.0f) return false;
	// A shield IC that does not throw at the player gives no disc to deflect: the shield weapon of the fight.
	if (!pTarget->bTargetsPlayer || m_Fight.mapLogged["power shield off " + pTarget->sName]) return false;
	std::string sKey = "power shield " + pTarget->sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		m_Fight.nPowerShieldKeeps++;
		Log(sId, "info", BlockFormat("%s is a shield IC: it blocks a far thrown disc, not a deflected one; keep the disc and block (power block %.0f, its health %.0f)",
			pTarget->sName.c_str(), PowerBlockDamage(), pTarget->fHealth));
	}
	return true;
}

bool CTestBot::PowerBlockHoldsThrow(const std::string& sId, const ThreatInfo* pTarget, float fNow)
{
	if (!m_Fight.bBlockMode || !pTarget || !pTarget->bTargetsPlayer) return false;
	bool bShield = IsShieldIC(*pTarget) && IsBlockableThreat(*pTarget) && PowerBlockDamage() > 0.0f && !m_Fight.mapLogged["power shield off " + pTarget->sName];
	if (!bShield && !PowerBlockKills(*pTarget))
	{
		m_Fight.fPowerWaitFrom = -1.0f;
		return false;
	}
	if (m_Fight.fPowerWaitFrom < 0.0f) m_Fight.fPowerWaitFrom = fNow;
	if (bShield && fNow - m_Fight.fPowerWaitFrom > kShieldWait)
	{
		Log(sId, "info", BlockFormat("%s did not throw for %.0f s: no more power block against it, the shield weapon", pTarget->sName.c_str(), kShieldWait));
		m_Fight.mapLogged["power shield off " + pTarget->sName] = true;
		m_Fight.fPowerWaitFrom = -1.0f;
		return false;
	}
	if (!bShield && fNow - m_Fight.fPowerWaitFrom > kPowerWait)
	{
		Log(sId, "info", BlockFormat("%s did not throw for %.0f s: throw the disc", pTarget->sName.c_str(), kPowerWait));
		m_Fight.fPowerWaitFrom = -1.0f;
		return false;
	}
	std::string sKey = BlockFormat("power wait %s %.0f", pTarget->sName.c_str(), m_Fight.fPowerWaitFrom);
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		m_Fight.nPowerWaits++;
		Log(sId, "info", BlockFormat("power block %.0f against %s (health %.0f): hold the block and wait for its throw", PowerBlockDamage(), pTarget->sName.c_str(), pTarget->fHealth));
	}
	return true;
}

void CTestBot::PowerBlockAim(const std::string& sId)
{
	// The disc that reaches the player first, and its thrower.
	LTVector vPos;
	g_pLTClient->GetObjectPos(g_pLTClient->GetClientObject(), &vPos);
	const Projectile* pIncoming = LTNULL;
	float fEta = kIncomingTime;
	for (size_t i = 0; i < m_Fight.aProjectiles.size(); ++i)
	{
		const Projectile& p = m_Fight.aProjectiles[i];
		float fSpeed2 = p.vVel.MagSqr();
		if (!p.bDisc || fSpeed2 < 100.0f) continue;
		float t = (vPos - p.vPos).Dot(p.vVel) / fSpeed2;
		if (t < 0.0f || t > fEta) continue;
		fEta = t;
		pIncoming = &p;
	}
	if (!pIncoming) return;
	const ThreatInfo* pFirer = LTNULL;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		if (m_Fight.aEnemies[t].sName == pIncoming->sFirer) pFirer = &m_Fight.aEnemies[t];
	}
	if (!pFirer) return;
	// Duels at TS 1 (alpha against IC_Regular): an aim at the thrower for a block that does not kill it cost health.
	// The plain block of the fight aims at the disc.
	if (!PowerBlockKills(*pFirer) && !IsShieldIC(*pFirer)) return;
	m_Fight.fPowerWaitFrom = Now();
	LTVector vEye = GetEyePos();
	LTVector vAim = pFirer->vPos + pFirer->vVel * (vEye.Dist(pFirer->vPos) / kPowerDeflectSpeed);
	// The block stops the disc only from the front: the view must stay within 80 degrees of the way back of the disc.
	LTVector vBack = -pIncoming->vVel, vView = vAim - vEye;
	vBack.y = vView.y = 0.0f;
	if (vBack.MagSqr() < 1.0f || vView.MagSqr() < 1.0f) return;
	vBack.Normalize();
	vView.Normalize();
	if (acosf(LTCLAMP(vBack.Dot(vView), -1.0f, 1.0f)) > kPowerFrontAngle) return;
	AimAt(vAim);
	if (m_Fight.sPowerAimAt != pFirer->sName || Now() - m_Fight.fLastPowerAim > 1.0f)
	{
		m_Fight.nPowerAims++;
		Log(sId, "info", BlockFormat("power block: aim at %s at %.0f (lead %.0f), its disc arrives in %.2f s, power %.0f", pFirer->sName.c_str(), vEye.Dist(pFirer->vPos),
			(pFirer->vVel * (vEye.Dist(pFirer->vPos) / kPowerDeflectSpeed)).Mag(), fEta, PowerBlockDamage()));
	}
	m_Fight.sPowerAimAt = pFirer->sName;
	m_Fight.fLastPowerAim = Now();
}

std::string CTestBot::PowerBlockCounts() const
{
	std::string sFriend = m_Fight.nFriendBlockStops ? BlockFormat(", %d blocks dropped for a friend", m_Fight.nFriendBlockStops) : std::string();
	if (!m_Fight.bBlockMode) return sFriend;
	return BlockFormat(", block mode: power %.0f, %d power aims, %d power waits, %d shield disc keeps", PowerBlockDamage(), m_Fight.nPowerAims, m_Fight.nPowerWaits, m_Fight.nPowerShieldKeeps) + sFriend;
}

bool CTestBot::BlockHitsFriend(const std::string& sId)
{
	// campaign-chain12 F8 m09-03: a held block sends a stopped disc along the view, and the Shield_prism damage killed
	// 11099_MP near RegCharge01 (the mission failed). With a friend near the view line, the block stays up.
	const float kDeflectReach = 1500.0f;
	if (PowerBlockDamage() <= 0.0f) return false;
	float fCos = cosf(m_fPitch);
	LTVector vDir(fCos * sinf(m_fYaw), -sinf(m_fPitch), fCos * cosf(m_fYaw));
	LTVector vEye = GetEyePos(), vFriend;
	if (!FriendNearShot(vEye, vEye + vDir * kDeflectReach, vFriend)) return false;
	std::string sKey = BlockFormat("friend block %.0f", floorf(Now() / 5.0f));
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		m_Fight.nFriendBlockStops++;
		Log(sId, "info", BlockFormat("no block: a character that is not hostile at (%.0f %.0f %.0f) is near the way of a deflected disc (power %.0f)",
			vFriend.x, vFriend.y, vFriend.z, PowerBlockDamage()));
	}
	return true;
}
