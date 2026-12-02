#include "StdAfx.h"
#include "TestBotThreats.h"
#include "PlayerObj.h"
#include "AI.h"
#include "AIBrain.h"
#include "AIButeMgr.h"
#include "AITarget.h"
#include "AINode.h"
#include "CharacterMgr.h"
#include "CharacterAlignment.h"
#include "Projectile.h"
#include "Weapon.h"
#include "ServerUtilities.h"
#include <stdarg.h>
#include <stdio.h>
#include <vector>

namespace
{
	// The attack ranges of an AI are in its brain, which is protected: a pointer to member reads it.
	struct BrainData : public CAIBrain
	{
		static const AIBM_Brain* Get(CAIBrain* pBrain) { return pBrain ? pBrain->*(&BrainData::m_pBrain) : LTNULL; }
	};

	// The weapon of a projectile is protected: a pointer to member reads it.
	struct ProjectileData : public CProjectile
	{
		static const WEAPON* Weapon(CProjectile* p) { return p->*(&ProjectileData::m_pWeaponData); }
	};

	void AppendF(std::string& s, const char* szFormat, ...)
	{
		char szBuf[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		s += szBuf;
	}

	std::string NameOf(HOBJECT hObj)
	{
		char szName[128];
		if (!hObj || g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)) != LT_OK || !szName[0]) return "-";
		for (char* p = szName; *p; ++p) if (*p == ' ') *p = '_';
		return szName;
	}

	bool GeometryOnly(HOBJECT hObj, void* pUserData)
	{
		return hObj != (HOBJECT)pUserData && (IsMainWorld(hObj) || GetObjectType(hObj) == OT_WORLDMODEL);
	}

	bool ClearLine(const LTVector& vFrom, const LTVector& vTo, HOBJECT hIgnore)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = GeometryOnly;
		query.m_pUserData = hIgnore;
		return !g_pLTServer->IntersectSegment(&query, &info);
	}

	bool IsVisible(HOBJECT hObj)
	{
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		return (dwFlags & FLAG_VISIBLE) != 0;
	}

	struct Hostile
	{
		CAI*		pAI;
		LTVector	vEye;
	};

	void GetHostiles(CPlayerObj* pPlayer, float fRadius, std::vector<Hostile>& aOut)
	{
		LTVector vPlayer;
		g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
		CTList<CCharacter*>* pList = g_pCharacterMgr->GetCharacterList(CCharacterMgr::kList_AIs);
		for (CCharacter** ppChar = pList ? pList->GetItem(TLIT_FIRST) : LTNULL; ppChar; ppChar = pList->GetItem(TLIT_NEXT))
		{
			CCharacter* pChar = *ppChar;
			if (!pChar || pChar->IsDead() || !IsAI(pChar->m_hObject)) continue;
			if (GetRelativeAlignment(pPlayer->GetRelationSet(), pChar->GetRelationData()) != BAD) continue;
			LTVector vPos;
			g_pLTServer->GetObjectPos(pChar->m_hObject, &vPos);
			if (fRadius > 0.0f && vPos.Dist(vPlayer) > fRadius) continue;
			Hostile h;
			h.pAI = (CAI*)pChar;
			h.vEye = h.pAI->GetEyePosition();
			aOut.push_back(h);
		}
	}

	void ForEachObject(HCLASS hClass, std::vector<HOBJECT>& aOut)
	{
		for (int nList = 0; nList < 2; ++nList)
		{
			HOBJECT hObj = LTNULL;
			while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
			{
				if (g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), hClass)) aOut.push_back(hObj);
			}
		}
	}
}

std::string TestBotThreats::Describe(CPlayerObj* pPlayer, float fRadius)
{
	std::string s;
	if (!pPlayer) return s;
	LTVector vPlayer;
	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
	std::vector<Hostile> aHostiles;
	GetHostiles(pPlayer, fRadius, aHostiles);
	for (size_t i = 0; i < aHostiles.size(); ++i)
	{
		CAI* pAI = aHostiles[i].pAI;
		LTVector vPos, vVel, vDims;
		g_pLTServer->GetObjectPos(pAI->m_hObject, &vPos);
		g_pPhysicsLT->GetVelocity(pAI->m_hObject, &vVel);
		g_pPhysicsLT->GetObjectDims(pAI->m_hObject, &vDims);
		CAITarget* pTarget = pAI->GetTarget();
		bool bTargetsPlayer = pAI->HasTarget() && pTarget && pTarget->GetObject() == pPlayer->m_hObject;
		bool bCanShoot = bTargetsPlayer && pTarget->IsVisibleFromWeapon();
		const AIBM_Brain* pBrain = BrainData::Get(pAI->GetBrain());
		CWeapon* pWeapon = pAI->GetCurrentWeapon();
		const char* szWeapon = pWeapon && pWeapon->GetWeaponData() ? pWeapon->GetWeaponData()->szName : "-";
		LTVector vChest = vPos;
		vChest.y += vDims.y * 0.3f;
		AppendF(s, "E %s %.0f %.0f %.0f %.0f %.0f %.0f %.0f %.0f %d %d %d %.0f %.0f %.0f %.0f %s\n", NameOf(pAI->m_hObject).c_str(),
			vPos.x, vPos.y, vPos.z, vVel.x, vVel.y, vVel.z, vDims.y, vPos.Dist(vPlayer),
			ClearLine(aHostiles[i].vEye, vPlayer, pPlayer->m_hObject) ? 1 : 0, bTargetsPlayer ? 1 : 0, bCanShoot ? 1 : 0,
			pAI->GetDestructible()->GetHitPoints(), pAI->GetDestructible()->GetMaxHitPoints(),
			pBrain ? pBrain->fAttackRangedRangeMin : 0.0f, pBrain ? pBrain->fAttackRangedRangeMax : 0.0f, szWeapon[0] ? szWeapon : "-");
	}

	static HCLASS s_hProjectile = g_pLTServer->GetClass("CProjectile");
	std::vector<HOBJECT> aObjects;
	if (s_hProjectile) ForEachObject(s_hProjectile, aObjects);
	for (size_t i = 0; i < aObjects.size(); ++i)
	{
		CProjectile* pProjectile = (CProjectile*)g_pLTServer->HandleToObject(aObjects[i]);
		HOBJECT hFirer = pProjectile ? pProjectile->GetFiredFrom() : LTNULL;
		if (!hFirer || hFirer == pPlayer->m_hObject) continue;
		LTVector vPos, vVel;
		g_pLTServer->GetObjectPos(aObjects[i], &vPos);
		if (vPos.Dist(vPlayer) > 1500.0f) continue;
		g_pPhysicsLT->GetVelocity(aObjects[i], &vVel);
		const WEAPON* pProjectileWeapon = ProjectileData::Weapon(pProjectile);
		AppendF(s, "P %.0f %.0f %.0f %.0f %.0f %.0f %s %s\n", vPos.x, vPos.y, vPos.z, vVel.x, vVel.y, vVel.z, NameOf(hFirer).c_str(),
			pProjectileWeapon && pProjectileWeapon->szName[0] ? pProjectileWeapon->szName : "-");
	}

	const char* const aszHealth[] = { "CoreDump", "PatchRoutine" };
	for (int n = 0; n < 2; ++n)
	{
		HCLASS hClass = g_pLTServer->GetClass(aszHealth[n]);
		aObjects.clear();
		if (hClass) ForEachObject(hClass, aObjects);
		for (size_t i = 0; i < aObjects.size(); ++i)
		{
			if (!IsVisible(aObjects[i])) continue;
			LTVector vPos;
			g_pLTServer->GetObjectPos(aObjects[i], &vPos);
			if (vPos.Dist(vPlayer) > LTMAX(fRadius, 1500.0f)) continue;
			AppendF(s, "H %s %.0f %.0f %.0f %s\n", NameOf(aObjects[i]).c_str(), vPos.x, vPos.y, vPos.z, aszHealth[n]);
		}
	}
	return s;
}

std::string TestBotThreats::DescribeCover(CPlayerObj* pPlayer, float fRadius)
{
	std::string s;
	if (!pPlayer) return s;
	LTVector vPlayer;
	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
	std::vector<Hostile> aHostiles;
	GetHostiles(pPlayer, 3000.0f, aHostiles);
	HCLASS hCover = g_pLTServer->GetClass("AINodeCover");
	std::vector<HOBJECT> aNodes;
	if (hCover) ForEachObject(hCover, aNodes);
	for (size_t i = 0; i < aNodes.size(); ++i)
	{
		AINode* pNode = (AINode*)g_pLTServer->HandleToObject(aNodes[i]);
		if (!pNode || pNode->IsDisabled() || pNode->GetPos().Dist(vPlayer) > fRadius) continue;
		// The player hides crouched at a cover node: the head of a crouched player must stay hidden.
		LTVector vHead = pNode->GetPos();
		vHead.y += 24.0f;
		bool bSeen = false;
		for (size_t h = 0; h < aHostiles.size() && !bSeen; ++h) bSeen = ClearLine(aHostiles[h].vEye, vHead, pPlayer->m_hObject);
		if (!bSeen) AppendF(s, "C %s %.0f %.0f %.0f\n", NameOf(aNodes[i]).c_str(), pNode->GetPos().x, pNode->GetPos().y, pNode->GetPos().z);
	}
	return s;
}
