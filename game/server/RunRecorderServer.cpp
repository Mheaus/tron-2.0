#include "StdAfx.h"
#include "RunRecorderServer.h"
#include "RunRecorder.h"
#include "AI.h"
#include "AIButeMgr.h"
#include "AIGoalAbstract.h"
#include "AIGoalMgr.h"
#include "AINode.h"
#include "AIState.h"
#include "AITarget.h"
#include "AIVolume.h"
#include "AIVolumeMgr.h"
#include "AIVolumeNeighbor.h"
#include "CharacterAlignment.h"
#include "CoreDump.h"
#include "DamageTypes.h"
#include "GameServerShell.h"
#include "PatchRoutine.h"
#include "PlayerObj.h"
#include "Projectile.h"
#include "Prop.h"
#include "ServerUtilities.h"
#include "Weapon.h"
#include <math.h>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
	using RunRecorder::Format;
	using RunRecorder::Quote;

	struct TemplateOf : public CAI
	{
		static const AIBM_Template* Get(CAI* pAI) { return pAI->*(&TemplateOf::m_pAITemplate); }
	};

	struct WeaponOf : public CProjectile
	{
		static const WEAPON* Get(CProjectile* p) { return p->*(&WeaponOf::m_pWeaponData); }
	};

	// The kinds of objects, in the order of the class test: the first class that matches gives the kind.
	struct KindClass { const char* szClass; const char* szKind; };
	const KindClass kKinds[] =
	{
		{ "CPlayerObj", "player" }, { "CAI", "ai" }, { "CCharacter", "char" }, { "CProjectile", "proj" },
		{ "CoreDump", "pickup" }, { "PatchRoutine", "pickup" }, { "PickupItem", "pickup" }, { "BuildNote", "pickup" },
		{ "LightCyclePowerup", "pickup" }, { "AmmoBox", "pickup" },
		{ "AINode", "node" },
		{ "Door", "door" }, { "Switch", "door" }, { "ActiveWorldModel", "door" },
		{ "Trigger", "trigger" }, { "VolumeBrush", "trigger" }, { "EnergyZone", "trigger" }, { "JumpVolume", "trigger" },
		{ "Prop", "prop" }, { "SecRezzer", "prop" }, { "ArchiveBin", "prop" }, { "IONode", "prop" }, { "TronTurret", "prop" },
		{ "Alarm", "prop" }, { "BinaryBit", "prop" }, { "DecisionObject", "prop" }, { "Breakable", "prop" },
		{ "WorldModel", "wm" },
	};
	const int kKindCount = (int)(sizeof(kKinds) / sizeof(kKinds[0]));

	struct Entry
	{
		int			nId;
		HCLASS		hClass;
		const char*	szKind;		// LTNULL: an object that the recorder skips
		std::string	sName;
		int			x, y, z, nYaw, nHp, nArmor, nFlags;
		std::string	sState, sGoal, sTarget, sWeapon;
		int			nSees;
		unsigned	nSeen;		// the number of the last pass that found the object
	};

	// The hits of one damager on one victim with one damage type within this time make one line (a damage volume hits in each frame).
	const unsigned kDamageMergeMs = 250;
	// Damage between two objects that are not characters merges over a longer time (volumes on props in each frame).
	const unsigned kWorldDamageMergeMs = 2000;

	struct DamageSum
	{
		bool		bSeen;
		unsigned	nMergeMs;
		unsigned	nLast;		// the time of the last line
		unsigned	nFirst;		// the time of the first merged hit
		int			nCount;		// the merged hits that wait for their line
		std::string	sHead;
		float		fRaw, fFinal, fAbsorb, fHitPoints, fArmor;
		DamageSum() : bSeen(false), nMergeMs(kDamageMergeMs), nLast(0), nFirst(0), nCount(0), fRaw(0.0f), fFinal(0.0f), fAbsorb(0.0f), fHitPoints(0.0f), fArmor(0.0f) {}
	};

	struct State
	{
		std::map<std::string, DamageSum>	mapDamage;
		std::unordered_map<HOBJECT, Entry>	mapObjects;
		int			nNextId;
		bool		bWorldPending;
		std::string	sWorld;
		HOBJECT		hPlayer;
		double		fRunGame;		// game seconds since the start of the recorder, over all worlds and loads
		double		fNextSample;
		double		fNextFull;
		double		fNextClock;
		unsigned	nPass;
		HCLASS		ahKind[kKindCount];
		bool		bClasses;
		State() : nNextId(1), bWorldPending(true), hPlayer(LTNULL), fRunGame(0.0), fNextSample(0.0), fNextFull(0.0), fNextClock(0.0), nPass(0), bClasses(false) {}
	};

	State& S()
	{
		static State s_State;
		return s_State;
	}

	double SampleStep()
	{
		static const double s_fStep = getenv("LT_RECORD_HZ") && atoi(getenv("LT_RECORD_HZ")) > 0 ? 1.0 / atoi(getenv("LT_RECORD_HZ")) : 0.1;
		return s_fStep;
	}

	std::string NameOf(HOBJECT hObj)
	{
		char szName[128];
		if (!hObj || g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)) != LT_OK) return std::string();
		return szName;
	}

	CPlayerObj* Player()
	{
		return CPlayerObj::GetPlayerObjList().empty() ? LTNULL : CPlayerObj::GetPlayerObjList().front();
	}

	const char* KindOf(HCLASS hClass)
	{
		State& s = S();
		if (!s.bClasses)
		{
			s.bClasses = true;
			for (int i = 0; i < kKindCount; ++i) s.ahKind[i] = g_pLTServer->GetClass(kKinds[i].szClass);
		}
		for (int i = 0; i < kKindCount; ++i)
		{
			if (s.ahKind[i] && g_pLTServer->IsKindOf(hClass, s.ahKind[i])) return kKinds[i].szKind;
		}
		return LTNULL;
	}

	bool IsKind(const Entry& e, const char* szKind) { return e.szKind && strcmp(e.szKind, szKind) == 0; }

	// The kinds that the short pass updates. The full pass (each second) updates the others: triggers and props.
	bool IsMoving(const Entry& e)
	{
		return IsKind(e, "player") || IsKind(e, "ai") || IsKind(e, "char") || IsKind(e, "proj") || IsKind(e, "door") || IsKind(e, "wm") || IsKind(e, "pickup");
	}

	// A name changes only for the kinds that a spawner can make again at the same handle.
	bool CanRespawn(const Entry& e) { return IsKind(e, "ai") || IsKind(e, "char") || IsKind(e, "proj") || IsKind(e, "pickup"); }

	const char* WeaponName(CWeapon* pWeapon)
	{
		return pWeapon && pWeapon->GetWeaponData() && pWeapon->GetWeaponData()->szName[0] ? pWeapon->GetWeaponData()->szName : "";
	}

	// The fields of a "u" line that changed since the last line, and the new values in the entry.
	std::string ReadFields(HOBJECT hObj, Entry& e, bool bAll)
	{
		std::string s;
		LTVector vPos;
		g_pLTServer->GetObjectPos(hObj, &vPos);
		int x = (int)floorf(vPos.x + 0.5f), y = (int)floorf(vPos.y + 0.5f), z = (int)floorf(vPos.z + 0.5f);
		if (bAll || abs(x - e.x) >= 4 || abs(y - e.y) >= 4 || abs(z - e.z) >= 4)
		{
			e.x = x; e.y = y; e.z = z;
			s += Format(",\"p\":[%d,%d,%d]", x, y, z);
		}
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		int nFlags = ((dwFlags & FLAG_VISIBLE) ? 1 : 0) | ((dwFlags & FLAG_SOLID) ? 2 : 0);
		if (bAll || nFlags != e.nFlags)
		{
			e.nFlags = nFlags;
			s += Format(",\"vis\":%d,\"sol\":%d", nFlags & 1, (nFlags >> 1) & 1);
		}
		const bool bChar = IsKind(e, "player") || IsKind(e, "ai") || IsKind(e, "char");
		if (bChar || IsKind(e, "proj"))
		{
			LTRotation rRot;
			g_pLTServer->GetObjectRotation(hObj, &rRot);
			LTVector vF = rRot.Forward();
			int nYaw = (int)floorf(atan2f(vF.x, vF.z) * 180.0f / MATH_PI + 0.5f);
			int nStep = abs(nYaw - e.nYaw);
			if (nStep > 180) nStep = 360 - nStep;
			if (bAll || nStep >= 10)
			{
				e.nYaw = nYaw;
				s += Format(",\"y\":%d", nYaw);
			}
		}
		CDestructible* pDamage = LTNULL;
		BaseClass* pBase = (BaseClass*)g_pLTServer->HandleToObject(hObj);
		if (bChar) pDamage = ((CCharacter*)pBase)->GetDestructible();
		else if (IsKind(e, "prop") && dynamic_cast<Prop*>(pBase)) pDamage = ((Prop*)pBase)->GetDestructible();
		if (pDamage)
		{
			int nHp = (int)ceilf(pDamage->GetHitPoints());
			int nArmor = (int)ceilf(pDamage->GetArmorPoints());
			if (bAll || nHp != e.nHp) { e.nHp = nHp; s += Format(",\"hp\":%d", nHp); }
			if (bAll || nArmor != e.nArmor) { e.nArmor = nArmor; s += Format(",\"ar\":%d", nArmor); }
		}
		if (IsKind(e, "ai"))
		{
			CAI* pAI = (CAI*)pBase;
			std::string sState = pAI->GetState() ? pAI->GetState()->GetName() : "";
			const CAIGoalAbstract* pGoal = pAI->GetGoalMgr() ? pAI->GetGoalMgr()->GetCurrentGoal() : LTNULL;
			const int nGoalNames = (int)(sizeof(s_aszGoalTypes) / sizeof(s_aszGoalTypes[0]));
			int nGoal = pGoal ? (int)((CAIGoalAbstract*)pGoal)->GetGoalType() : -1;
			std::string sGoal = nGoal >= 0 && nGoal < nGoalNames ? s_aszGoalTypes[nGoal] : "";
			CAITarget* pTarget = pAI->HasTarget() ? pAI->GetTarget() : LTNULL;
			std::string sTarget = pTarget ? NameOf(pTarget->GetObject()) : "";
			int nSees = pTarget ? ((pTarget->IsVisibleFromEye() ? 1 : 0) | (pTarget->IsVisibleFromWeapon() ? 2 : 0)) : 0;
			std::string sWeapon = WeaponName(pAI->GetCurrentWeapon());
			if (bAll || sState != e.sState) { e.sState = sState; s += ",\"st\":" + Quote(sState); }
			if (bAll || sGoal != e.sGoal) { e.sGoal = sGoal; s += ",\"g\":" + Quote(sGoal); }
			if (bAll || sTarget != e.sTarget) { e.sTarget = sTarget; s += ",\"tg\":" + Quote(sTarget); }
			if (bAll || nSees != e.nSees) { e.nSees = nSees; s += Format(",\"tv\":%d", nSees); }
			if (bAll || sWeapon != e.sWeapon) { e.sWeapon = sWeapon; s += ",\"w\":" + Quote(sWeapon); }
		}
		if (IsKind(e, "pickup"))
		{
			int nHp = -2, nEnergy = -2;
			if (CoreDump* pDump = dynamic_cast<CoreDump*>(pBase)) { nHp = (int)pDump->GetHitPoints(); nEnergy = (int)pDump->GetEnergy(); }
			else if (PatchRoutine* pPatch = dynamic_cast<PatchRoutine*>(pBase)) { nHp = pPatch->GetHealth(); nEnergy = pPatch->GetEnergy(); }
			if (nHp != -2 && (bAll || nHp != e.nHp || nEnergy != e.nArmor))
			{
				e.nHp = nHp; e.nArmor = nEnergy;
				s += Format(",\"gv\":[%d,%d]", nHp, nEnergy);
			}
		}
		return s;
	}

	void Spawn(HOBJECT hObj, Entry& e, bool bActive)
	{
		State& s = S();
		e.nId = s.nNextId++;
		e.x = e.y = e.z = 0;
		e.nYaw = 0; e.nHp = e.nArmor = e.nFlags = e.nSees = 0;
		e.sState.clear(); e.sGoal.clear(); e.sTarget.clear(); e.sWeapon.clear();
		char szClass[64] = "";
		g_pLTServer->GetClassName(e.hClass, szClass, sizeof(szClass));
		LTVector vDims(0.0f, 0.0f, 0.0f);
		g_pPhysicsLT->GetObjectDims(hObj, &vDims);
		std::string sLine = Format("{\"k\":\"sp\",\"t\":%u,\"id\":%d,\"kd\":\"%s\",\"c\":%s,\"n\":%s,\"d\":[%d,%d,%d]", RunRecorder::Ms(), e.nId, e.szKind,
			Quote(szClass).c_str(), Quote(e.sName).c_str(), (int)vDims.x, (int)vDims.y, (int)vDims.z);
		BaseClass* pBase = (BaseClass*)g_pLTServer->HandleToObject(hObj);
		if (!bActive) sLine += ",\"on\":0";
		if (IsKind(e, "ai") || IsKind(e, "char"))
		{
			CCharacter* pChar = (CCharacter*)pBase;
			sLine += Format(",\"mhp\":%d", (int)pChar->GetDestructible()->GetMaxHitPoints());
			CPlayerObj* pPlayer = Player();
			if (pPlayer)
			{
				CharacterClass eClass = GetRelativeAlignment(pPlayer->GetRelationSet(), pChar->GetRelationData());
				sLine += Format(",\"al\":\"%s\"", eClass == BAD ? "bad" : (eClass == GOOD ? "good" : (eClass == NEUTRAL ? "neutral" : "other")));
			}
			if (IsKind(e, "ai"))
			{
				const AIBM_Template* pTemplate = TemplateOf::Get((CAI*)pChar);
				if (pTemplate) sLine += ",\"tpl\":" + Quote(pTemplate->szName);
			}
		}
		else if (IsKind(e, "node"))
		{
			AINode* pNode = (AINode*)pBase;
			const int nTypeNames = (int)(sizeof(s_aszAINodeTypes) / sizeof(s_aszAINodeTypes[0]));
			int nType = (int)pNode->GetType();
			sLine += ",\"nt\":" + Quote(nType >= 0 && nType < nTypeNames ? s_aszAINodeTypes[nType] : "");
		}
		else if (IsKind(e, "proj"))
		{
			CProjectile* pProjectile = (CProjectile*)pBase;
			const WEAPON* pWeapon = WeaponOf::Get(pProjectile);
			LTVector vVel(0.0f, 0.0f, 0.0f);
			g_pPhysicsLT->GetVelocity(hObj, &vVel);
			sLine += ",\"fr\":" + Quote(NameOf(pProjectile->GetFiredFrom())) + ",\"w\":" + Quote(pWeapon ? pWeapon->szName : "")
				+ Format(",\"v\":[%d,%d,%d]", (int)vVel.x, (int)vVel.y, (int)vVel.z);
		}
		RunRecorder::Line(sLine + ReadFields(hObj, e, true) + "}");
	}

	void Remove(const Entry& e)
	{
		RunRecorder::Line(Format("{\"k\":\"rm\",\"t\":%u,\"id\":%d}", RunRecorder::Ms(), e.nId));
	}

	// Finds the object in the table, or adds it. A handle of a removed object can come back as another object: a new
	// class, or a new name, makes a new entry.
	Entry* Track(HOBJECT hObj, bool bActive, bool bCheckName)
	{
		State& s = S();
		HCLASS hClass = g_pLTServer->GetObjectClass(hObj);
		std::unordered_map<HOBJECT, Entry>::iterator it = s.mapObjects.find(hObj);
		if (it != s.mapObjects.end() && it->second.hClass == hClass)
		{
			Entry& e = it->second;
			if (!e.szKind || !(bCheckName || CanRespawn(e)) || NameOf(hObj) == e.sName) return &e;
		}
		if (it != s.mapObjects.end() && it->second.szKind) Remove(it->second);
		Entry& e = s.mapObjects[hObj];
		e.hClass = hClass;
		e.szKind = KindOf(hClass);
		e.sName = NameOf(hObj);
		e.nSeen = s.nPass;
		if (e.szKind) Spawn(hObj, e, bActive);
		return &e;
	}

	void WriteMap()
	{
		if (!g_pAIVolumeMgr) return;
		std::map<AIVolume*, int> mapIndex;
		std::string sVols, sLinks;
		uint32 nCount = g_pAIVolumeMgr->GetNumVolumes();
		for (uint32 i = 0; i < nCount; ++i) mapIndex[g_pAIVolumeMgr->GetVolume(i)] = (int)i;
		for (uint32 i = 0; i < nCount; ++i)
		{
			AIVolume* pVolume = g_pAIVolumeMgr->GetVolume(i);
			if (!pVolume) continue;
			const LTVector& a = pVolume->GetFrontTopLeft();
			const LTVector& b = pVolume->GetBackBottomRight();
			sVols += Format("%s[%s,%d,%d,%d,%d,%d,%d,%d]", sVols.empty() ? "" : ",", Quote(::ToString(pVolume->GetName())).c_str(),
				(int)LTMIN(a.x, b.x), (int)LTMIN(a.z, b.z), (int)LTMAX(a.x, b.x), (int)LTMAX(a.z, b.z), (int)LTMIN(a.y, b.y), (int)LTMAX(a.y, b.y),
				pVolume->IsVolumeEnabled() ? 1 : 0);
			for (uint32 n = 0; n < pVolume->GetNumNeighbors(); ++n)
			{
				AIVolumeNeighbor* pNeighbor = pVolume->GetNeighborByIndex(n);
				std::map<AIVolume*, int>::iterator it = pNeighbor ? mapIndex.find(pNeighbor->GetVolume()) : mapIndex.end();
				if (it != mapIndex.end() && it->second > (int)i) sLinks += Format("%s[%u,%d]", sLinks.empty() ? "" : ",", i, it->second);
			}
		}
		RunRecorder::Line(Format("{\"k\":\"map\",\"t\":%u,\"vols\":[", RunRecorder::Ms()) + sVols + "],\"links\":[" + sLinks + "]}");
	}

	void Scan(bool bFull)
	{
		State& s = S();
		s.nPass++;
		for (int nList = 0; nList < (bFull ? 2 : 1); ++nList)
		{
			HOBJECT hObj = LTNULL;
			while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
			{
				Entry* pEntry = Track(hObj, nList == 0, bFull);
				pEntry->nSeen = s.nPass;
				if (!pEntry->szKind || IsKind(*pEntry, "node")) continue;
				if (!bFull && !IsMoving(*pEntry)) continue;
				std::string sFields = ReadFields(hObj, *pEntry, false);
				if (!sFields.empty()) RunRecorder::Line(Format("{\"k\":\"u\",\"t\":%u,\"id\":%d", RunRecorder::Ms(), pEntry->nId) + sFields + "}");
			}
		}
		// A full pass reads both lists: an object that it does not find is gone. A short pass reads the active list
		// only, so it can only see that a projectile is gone.
		for (std::unordered_map<HOBJECT, Entry>::iterator it = s.mapObjects.begin(); it != s.mapObjects.end();)
		{
			Entry& e = it->second;
			if (e.nSeen != s.nPass && (bFull || IsKind(e, "proj")))
			{
				if (e.szKind) Remove(e);
				it = s.mapObjects.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	int IdOf(HOBJECT hObj)
	{
		if (!hObj) return 0;
		std::unordered_map<HOBJECT, Entry>::iterator it = S().mapObjects.find(hObj);
		return it != S().mapObjects.end() && it->second.szKind ? it->second.nId : 0;
	}

	std::string PosOf(HOBJECT hObj)
	{
		LTVector v(0.0f, 0.0f, 0.0f);
		if (hObj) g_pLTServer->GetObjectPos(hObj, &v);
		return Format("[%d,%d,%d]", (int)floorf(v.x + 0.5f), (int)floorf(v.y + 0.5f), (int)floorf(v.z + 0.5f));
	}

	void FlushDamage(bool bAll)
	{
		unsigned nNow = RunRecorder::Ms();
		std::map<std::string, DamageSum>& mapDamage = S().mapDamage;
		for (std::map<std::string, DamageSum>::iterator it = mapDamage.begin(); it != mapDamage.end();)
		{
			DamageSum& d = it->second;
			if (d.nCount > 0 && (bAll || nNow - d.nFirst >= d.nMergeMs))
			{
				RunRecorder::Line(Format("{\"k\":\"dmg\",\"t\":%u,", d.nFirst) + d.sHead + Format(",\"raw\":%.1f,\"fin\":%.1f,\"abs\":%.1f,\"hp\":%.1f,\"ar\":%.1f,\"n\":%d}",
					d.fRaw, d.fFinal, d.fAbsorb, d.fHitPoints, d.fArmor, d.nCount));
				d.nCount = 0;
				d.nLast = nNow;
			}
			if (d.nCount == 0 && (bAll || nNow - d.nLast > 5000)) it = mapDamage.erase(it);
			else ++it;
		}
	}
}

void RunRecorderServer::OnPreStartWorld()
{
	if (!RunRecorder::On()) return;
	FlushDamage(true);
	State& s = S();
	s.mapObjects.clear();
	s.bWorldPending = true;
}

void RunRecorderServer::Update(float fElapsed)
{
	if (!RunRecorder::On()) return;
	State& s = S();
	s.fRunGame += fElapsed;
	CPlayerObj* pPlayer = Player();
	const char* szWorld = g_pGameServerShell ? g_pGameServerShell->GetCurLevel() : LTNULL;
	FlushDamage(false);
	if (!pPlayer || !szWorld || !szWorld[0]) return;
	if (s.bWorldPending || s.sWorld != szWorld || s.hPlayer != pPlayer->m_hObject)
	{
		bool bSameWorld = s.sWorld == szWorld;
		s.mapObjects.clear();
		s.nNextId = 1;
		s.bWorldPending = false;
		s.sWorld = szWorld;
		s.hPlayer = pPlayer->m_hObject;
		RunRecorder::Line(Format("{\"k\":\"world\",\"t\":%u,\"n\":%s,\"same\":%d,\"rg\":%.0f}", RunRecorder::Ms(), Quote(szWorld).c_str(), bSameWorld ? 1 : 0, s.fRunGame * 1000.0));
		WriteMap();
		s.fNextSample = s.fNextFull = s.fNextClock = s.fRunGame;
	}
	if (s.fRunGame >= s.fNextClock)
	{
		s.fNextClock = s.fRunGame + 0.5;
		RunRecorder::Line(Format("{\"k\":\"clk\",\"t\":%u,\"rg\":%.0f,\"gt\":%.3f}", RunRecorder::Ms(), s.fRunGame * 1000.0, g_pLTServer->GetTime()));
	}
	if (s.fRunGame < s.fNextSample) return;
	s.fNextSample = s.fRunGame + SampleStep();
	bool bFull = s.fRunGame >= s.fNextFull;
	if (bFull) s.fNextFull = s.fRunGame + 1.0;
	Scan(bFull);
}

void RunRecorderServer::NoteDamage(HOBJECT hVictim, HOBJECT hDamager, int eType, float fRaw, float fFinal, float fAbsorb, float fHitPoints, float fArmor)
{
	if (!RunRecorder::On() || (fRaw <= 0.0f && fFinal <= 0.0f)) return;
	char szKey[64];
	snprintf(szKey, sizeof(szKey), "%p %p %d", (void*)hVictim, (void*)hDamager, eType);
	DamageSum& d = S().mapDamage[szKey];
	if (!d.bSeen && !IsCharacter(hVictim) && !(hDamager && IsCharacter(hDamager))) d.nMergeMs = kWorldDamageMergeMs;
	unsigned nNow = RunRecorder::Ms();
	std::string sHead = Format("\"v\":%d,\"vn\":%s,\"vp\":%s,\"a\":%d,\"an\":%s,\"ap\":%s,\"ty\":%d,\"tn\":%s", IdOf(hVictim), Quote(NameOf(hVictim)).c_str(),
		PosOf(hVictim).c_str(), IdOf(hDamager), Quote(NameOf(hDamager)).c_str(), PosOf(hDamager).c_str(), eType, Quote(TronDamageTypeName((DamageType)eType)).c_str());
	if (d.nCount == 0 && (!d.bSeen || nNow - d.nLast >= d.nMergeMs))
	{
		d.bSeen = true;
		d.nLast = nNow;
		RunRecorder::Line(Format("{\"k\":\"dmg\",\"t\":%u,", nNow) + sHead + Format(",\"raw\":%.1f,\"fin\":%.1f,\"abs\":%.1f,\"hp\":%.1f,\"ar\":%.1f}", fRaw, fFinal, fAbsorb, fHitPoints, fArmor));
		return;
	}
	if (d.nCount == 0)
	{
		d.nFirst = nNow;
		d.sHead = sHead;
		d.fHitPoints = fHitPoints;
		d.fArmor = fArmor;
		d.fRaw = d.fFinal = d.fAbsorb = 0.0f;
	}
	d.nCount++;
	d.fRaw += fRaw;
	d.fFinal += fFinal;
	d.fAbsorb += fAbsorb;
}

void RunRecorderServer::NoteDeath(HOBJECT hCharacter)
{
	if (!RunRecorder::On()) return;
	CCharacter* pChar = dynamic_cast<CCharacter*>((BaseClass*)g_pLTServer->HandleToObject(hCharacter));
	HOBJECT hDamager = pChar ? pChar->GetDestructible()->GetLastDamager() : LTNULL;
	RunRecorder::Line(Format("{\"k\":\"death\",\"t\":%u,\"id\":%d,\"n\":%s,\"p\":%s,\"by\":%s,\"ty\":%s}", RunRecorder::Ms(), IdOf(hCharacter),
		Quote(NameOf(hCharacter)).c_str(), PosOf(hCharacter).c_str(), Quote(NameOf(hDamager)).c_str(),
		Quote(pChar ? TronDamageTypeName(pChar->GetDestructible()->GetLastDamageType()) : "").c_str()));
}

void RunRecorderServer::NoteLevelMsg(ILTBaseClass* pSender, ILTBaseClass* pOwner, const char* szTargets, const char* szMsg)
{
	if (!RunRecorder::On()) return;
	RunRecorder::Line(Format("{\"k\":\"msg\",\"t\":%u,\"from\":%s,\"own\":%s,\"to\":%s,\"m\":%s}", RunRecorder::Ms(),
		Quote(pSender ? NameOf(pSender->m_hObject) : std::string()).c_str(), Quote(pOwner ? NameOf(pOwner->m_hObject) : std::string()).c_str(),
		Quote(szTargets ? szTargets : "").c_str(), Quote(szMsg ? szMsg : "").c_str()));
}

void RunRecorderServer::NoteProjectile(HOBJECT hProjectile)
{
	if (!RunRecorder::On() || S().bWorldPending || !hProjectile) return;
	Entry* pEntry = Track(hProjectile, true, true);
	pEntry->nSeen = S().nPass;
}

void RunRecorderServer::NoteImpact(HOBJECT hProjectile, HOBJECT hObj)
{
	if (!RunRecorder::On() || !hProjectile) return;
	RunRecorder::Line(Format("{\"k\":\"hit\",\"t\":%u,\"id\":%d,\"o\":%s,\"p\":%s}", RunRecorder::Ms(), IdOf(hProjectile),
		Quote(hObj ? (IsMainWorld(hObj) ? std::string("world") : NameOf(hObj)) : std::string()).c_str(), PosOf(hProjectile).c_str()));
}
