// ----------------------------------------------------------------------- //
//
// MODULE  : ClientMsgGate.cpp
//
// PURPOSE : Checks the messages of the remote players of a multiplayer game before the server uses them
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "ClientMsgGate.h"
#include "ClientMsgRules.h"
#include "FXButeMgr.h"
#include "GameServerShell.h"
#include "PlayerObj.h"
#include "ServerUtilities.h"
#include "SubroutineButes.h"
#include "Weapon.h"
#include "WeaponFireInfo.h"
#include "WeaponMgr.h"

#include <chrono>
#include <cstdarg>

using namespace ClientMsgRules;

namespace
{
	// The fire point is on the weapon in the hand. The player of the client is ahead of the server by the delay.
	const float kMaxFireDistance = 600.0f;

	const float kMaxCorrodeSeconds = 60.0f;

	// The highest value of a key in the versions of a subroutine, or the value without the subroutine.
	float GetHighestValue(const char* pszSubroutine, const char* pszKey, float fWithout)
	{
		float fHighest = fWithout;
		if (!pszSubroutine || !pszSubroutine[0] || !IsSubroutineName(pszSubroutine))
			return fHighest;
		for (uint8 nVersion = 0; nVersion < 3; nVersion++)
		{
			float fValue = 0.0f;
			if (GetSubroutineVersionFloat(pszSubroutine, pszKey, nVersion, false, fValue))
				fHighest = LTMAX(fHighest, fValue);
			if (GetSubroutineVersionFloat(pszSubroutine, pszKey, nVersion, true, fValue))
				fHighest = LTMAX(fHighest, fValue);
		}
		return fHighest;
	}
}

void ClientMsgGate::LogRefusal(HCLIENT hSender, const char* pszFormat, ...)
{
	const uint32 kLinesPerSecond = 4;
	typedef std::chrono::steady_clock Clock;
	static Clock::time_point s_Second;
	static uint32 s_nLines = 0;
	static uint32 s_nNotLogged = 0;
	const Clock::time_point now = Clock::now();
	if (now - s_Second >= std::chrono::seconds(1))
	{
		if (s_nNotLogged)
			g_pLTServer->CPrint("Refused %u more messages of remote players.", s_nNotLogged);
		s_Second = now;
		s_nLines = s_nNotLogged = 0;
	}
	if (s_nLines >= kLinesPerSecond)
	{
		s_nNotLogged++;
		return;
	}
	s_nLines++;

	char szText[256];
	va_list args;
	va_start(args, pszFormat);
	LTVSNPrintF(szText, sizeof(szText), pszFormat, args);
	va_end(args);
	g_pLTServer->CPrint("Refused a message of client %u: %s", hSender ? g_pLTServer->GetClientID(hSender) : 0xFFFF, szText);
}

bool ClientMsgGate::IsRemotePlayer(HCLIENT hClient)
{
	return IsMultiplayerGame() && !(hClient && (g_pLTServer->GetClientInfoFlags(hClient) & CIF_LOCAL));
}

bool ClientMsgGate::Allows(HCLIENT hSender, uint8 nMessage)
{
	if (!IsRemotePlayer(hSender))
		return true;

	if (IsHostOnly(nMessage))
	{
		if (!IsQuietRefusal(nMessage))
			LogRefusal(hSender, "message %u is for the host only", (uint32)nMessage);
		return false;
	}

	CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hSender);
	if ((!pPlayer || !pPlayer->HasDoneHandshake()) && !IsAllowedBeforeHandshake(nMessage))
	{
		// A joining client stops the loop sound of its weapon before it is in the game.
		if (nMessage != MID_WEAPON_SOUND_LOOP)
			LogRefusal(hSender, "message %u before the handshake", (uint32)nMessage);
		return false;
	}
	return true;
}

bool ClientMsgGate::IsNear(CPlayerObj* pPlayer, const LTVector& vPos, float fMax)
{
	LTVector vPlayer;
	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
	return InRange((vPos - vPlayer).Mag(), 0.0f, fMax);
}

bool ClientMsgGate::IsInReach(CPlayerObj* pPlayer, HOBJECT hTarget)
{
	LTVector vPlayer, vTarget, vDims;
	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
	g_pLTServer->GetObjectPos(hTarget, &vTarget);
	g_pPhysicsLT->GetObjectDims(hTarget, &vDims);
	const LTVector vApart(LTMAX((float)fabs(vTarget.x - vPlayer.x) - vDims.x, 0.0f), LTMAX((float)fabs(vTarget.y - vPlayer.y) - vDims.y, 0.0f),
		LTMAX((float)fabs(vTarget.z - vPlayer.z) - vDims.z, 0.0f));
	return InRange(vApart.Mag(), 0.0f, kReach);
}

bool ClientMsgGate::AllowsObjectMessage(HCLIENT hSender, CPlayerObj* pPlayer, HOBJECT hTarget, uint32 nMessage)
{
	if (!IsRemotePlayer(hSender))
		return true;

	switch (GetObjectMessage(nMessage))
	{
		case kObjectMessage_Any:
			return true;
		case kObjectMessage_OwnPlayer:
			if (hTarget == pPlayer->m_hObject)
				return true;
			LogRefusal(hSender, "object message %u for the player of another client", nMessage);
			return false;
		case kObjectMessage_InReach:
			if (IsInReach(pPlayer, hTarget))
				return true;
			LogRefusal(hSender, "object message %u for an object out of reach", nMessage);
			return false;
		default:
			LogRefusal(hSender, "object message %u does not come from a client", nMessage);
			return false;
	}
}

bool ClientMsgGate::CheckFire(HCLIENT hSender, CPlayerObj* pPlayer, CWeapon* pWeapon, WeaponFireInfo& info)
{
	if (!IsRemotePlayer(hSender))
		return true;

	const WEAPON* pWeaponData = pWeapon->GetWeaponData();
	const AMMO* pAmmoData = pWeapon->GetAmmoData();
	if (!pWeaponData || !pAmmoData)
		return false;

	if (!IsNear(pPlayer, info.vFirePos, kMaxFireDistance))
	{
		LogRefusal(hSender, "shot from (%.0f %.0f %.0f), too far from the player", VEC_EXPAND(info.vFirePos));
		return false;
	}
	if (!IsNear(pPlayer, info.vFlashPos, kMaxFireDistance))
		info.vFlashPos = info.vFirePos;

	const float fLength = info.vPath.Mag();
	if (!InRange(fLength, 0.01f, 100.0f))
	{
		LogRefusal(hSender, "shot without a direction");
		return false;
	}
	info.vPath /= fLength;

	info.nFireTimestamp = LimitShotTime(info.nFireTimestamp, (uint32)(g_pLTServer->GetTime() * 1000.0f));

	// The client sends the values of its subroutines. The server has the same tables and knows the highest ones.
	const char* pszSubroutine = pWeaponData->szSubroutineNeeded;
	info.fDamageMultiplier = LimitTo(info.fDamageMultiplier, 0.0f, GetHighestValue(pszSubroutine, "DamageMultiplier", 1.0f), 1.0f);
	info.fRange = LimitTo(info.fRange, 0.0f, GetHighestValue(pszSubroutine, "Range", (float)pWeaponData->nRange), 0.0f);
	// The charge goes from 0 to 1, and it raises the number of vectors by the same part.
	info.fChargeDamageMultiplier = LimitTo(info.fChargeDamageMultiplier, 1.0f, 2.0f, 1.0f);
	const float fVectors = GetHighestValue(pszSubroutine, "VectorsPerRound", (float)LTMAX(pWeaponData->nVectorsPerRound, 1));
	info.nVectorsPerRound = (uint8)LimitTo((float)info.nVectorsPerRound, 0.0f, LTMIN(fVectors * info.fChargeDamageMultiplier + 0.5f, 255.0f), 0.0f);

	const PROJECTILECLASSDATA* pClassData = pAmmoData->pProjectileFX ? pAmmoData->pProjectileFX->pClassData : LTNULL;
	if (info.bOverrideVelocity)
	{
		const BALLCLASSDATA* pBall = dynamic_cast<const BALLCLASSDATA*>(pClassData);
		const float fMax = pBall ? LTMAX(pBall->fMinThrowVelocity, pBall->fMaxThrowVelocity) : 0.0f;
		info.fOverrideVelocity = LimitTo(info.fOverrideVelocity, 0.0f, fMax, fMax);
		if (!pBall)
			info.bOverrideVelocity = LTFALSE;
	}
	if (const CLUSTERDISCCLASSDATA* pCluster = dynamic_cast<const CLUSTERDISCCLASSDATA*>(pClassData))
	{
		const int nMost = LTMAX(pCluster->nShardsTotalMin, LTMAX(pCluster->nShardsTotalMax, pCluster->nShardsTotalSurge)) +
			LTMAX(pCluster->nShardsTotalPerturbMin, LTMAX(pCluster->nShardsTotalPerturbMax, pCluster->nShardsTotalPerturbSurge));
		info.nNumberOfShards = (uint8)LTMIN((int)info.nNumberOfShards, LTCLAMP(nMost, 0, 255));
	}

	SubroutineFireData& data = info.subroutineFire;
	data.fMegaHurtzDamageMultiplier = LimitTo(data.fMegaHurtzDamageMultiplier, 0.0f, GetHighestValue("MegaHurtz", "DamageMultiplier", 1.0f), 1.0f);
	data.fPrimitiveChargeDamageMultiplier = LimitTo(data.fPrimitiveChargeDamageMultiplier, 0.0f, GetHighestValue("Primitive_charge", "DamageMultiplier", 1.0f), 1.0f);
	data.fCorrodeAmount = LimitTo(data.fCorrodeAmount, 0.0f, GetHighestValue("Corrode", "CorrodeAmount", 0.0f), 0.0f);
	data.fCorrodeDuration = LimitTo(data.fCorrodeDuration, 0.0f, LTMIN(GetHighestValue("Corrode", "CorrodeDuration", 0.0f), kMaxCorrodeSeconds), 0.0f);

	if (info.hClientObjImpact && !InRange((info.vClientObjImpactPos - info.vFirePos).Mag(), 0.0f, (info.fRange > 0.0f ? info.fRange : (float)pWeaponData->nRange) + kMaxFireDistance))
		info.hClientObjImpact = INVALID_HOBJECT;
	return true;
}
