#include "Stdafx.h"
#include "TestBot.h"
#include "RunRecorder.h"
#include "CharacterFX.h"
#include "PlayerStats.h"
#include <stdarg.h>
#include <stdio.h>
#include <sstream>
#include <strings.h>

// The target choice of the fights and of defend. A hard target takes long to kill: a far shield IC blocks each disc
// and needs the vector weapon, and an AI that loses no health as the target for kHardTime is hard too. While the bot works
// on a hard target, an AI that hurts the player now or can shoot it from near (a pressing AI) comes first if it is not
// hard itself. After the pressing AIs, the hard target comes back: its usual score is the highest again.
namespace
{
	const float kPressRecent	= 3.0f;		// a hit on the player in this time makes its AI pressing
	const float kPressNear		= 700.0f;	// an AI that can shoot the player within this distance is pressing
	const float kPressMelee		= 300.0f;	// a melee AI within this distance is pressing
	const int	kMeleeAI		= 2;		// kAIWeap_Melee of the server
	const float kHardTime		= 8.0f;
	const float kQuickHealth	= 100.0f;	// about one hit of the disc at the head, or of LOL
	const float kPressFactor	= 2.5f;
	const float kQuickFactor	= 1.5f;
	const float kHoldFactor		= 2.0f;	// the current target keeps its place against a small change of the scores

	// defend: the damager of the player within this time comes before the enemy nearest to the point.
	const float kDefendHurtRecent	= 3.0f;
	const float kDefendPoll			= 0.5f;
	// defend: a fight starts after a hit while the defence has no shot, or after kNoLineHits hits in kNoLineTime from an
	// AI with no line of fire.
	const float kDefendNoShotHurt	= 1.5f;
	const int	kNoLineHits			= 2;
	const float kNoLineTime			= 4.0f;
	const float kDefendFightQuiet	= 4.0f;
	const float kDefendFightTimeout	= 60.0f;
	const float kDefendFightRadius	= 1500.0f;

	std::string TargetFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool HasArg(const std::vector<std::string>& a, const char* szName)
	{
		for (size_t i = 0; i < a.size(); ++i)
		{
			if (strcasecmp(a[i].c_str(), szName) == 0) return true;
		}
		return false;
	}
}

void CTestBot::UpdatePressing(float fRadius)
{
	if (m_Choice.fFightStart != m_Fight.fStartTime) m_Choice = TargetChoice();
	m_Choice.fFightStart = m_Fight.fStartTime;
	m_Choice.setPressing.clear();
	// The sight of an AI comes and goes from one server answer to the next: a pressing AI stays pressing for kPressRecent.
	const float fNow = Now();
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		const ThreatInfo& e = m_Fight.aEnemies[t];
		if (e.fDist <= fRadius && IsPressing(e)) m_Choice.mapPressSeen[e.sName] = fNow;
		std::map<std::string, float>::const_iterator it = m_Choice.mapPressSeen.find(e.sName);
		if (e.fDist <= fRadius && it != m_Choice.mapPressSeen.end() && fNow - it->second < kPressRecent) m_Choice.setPressing.insert(e.sName);
	}
}

bool CTestBot::IsPressing(const ThreatInfo& t) const
{
	std::map<std::string, float>::const_iterator it = m_Fight.mapLastHitBy.find(t.sName);
	if (it != m_Fight.mapLastHitBy.end() && Now() - it->second < kPressRecent) return true;
	if (t.nAIWeaponType == kMeleeAI) return t.fDist < kPressMelee;
	return t.bCanShoot && t.fDist < kPressNear;
}

bool CTestBot::IsHardTarget(const ThreatInfo& t) const
{
	if (IsShieldIC(t) && !DiscTooNearToBlock(t)) return true;
	return m_Choice.sName == t.sName && Now() - m_Choice.fSince > kHardTime;
}

const CTestBot::ThreatInfo* CTestBot::EasyRival(const ThreatInfo& t) const
{
	// An AI that is not hard and that is pressing, or that one hit can kill.
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		if (e.sName == t.sName || IsHardTarget(e) || !FocusAllows(&e)) continue;
		if (m_Choice.setPressing.count(e.sName) || (e.fHealth > 0.0f && e.fHealth <= kQuickHealth)) return &e;
	}
	return LTNULL;
}

float CTestBot::TargetChoiceFactor(const ThreatInfo& t, bool bCurrent) const
{
	// A hard target that waits for an easy AI takes no bonus, and the shield factor comes off.
	if (IsHardTarget(t) && EasyRival(t))
	{
		float fShield = ShieldTargetFactor(t);
		return fShield > 1.0f ? 1.0f / fShield : 1.0f;
	}
	float f = 1.0f;
	if (m_Choice.setPressing.count(t.sName)) f *= kPressFactor;
	if (t.fHealth > 0.0f && t.fHealth <= kQuickHealth) f *= kQuickFactor;
	if (bCurrent) f *= kHoldFactor;
	return f;
}

std::string CTestBot::PressReason(const ThreatInfo& t) const
{
	std::map<std::string, float>::const_iterator it = m_Fight.mapLastHitBy.find(t.sName);
	if (it != m_Fight.mapLastHitBy.end() && Now() - it->second < kPressRecent) return TargetFormat("it hurt the player %.1f s ago", Now() - it->second);
	if (t.nAIWeaponType == kMeleeAI) return TargetFormat("melee at %.0f", t.fDist);
	return TargetFormat("it can shoot the player at %.0f", t.fDist);
}

void CTestBot::NoteTargetChoice(const std::string& sId, const ThreatInfo* pBest)
{
	const float fNow = Now();
	if (!pBest) return;
	if (pBest->sName == m_Choice.sName)
	{
		if (pBest->fHealth < m_Choice.fHealth - 0.01f) m_Choice.fSince = fNow;
		m_Choice.fHealth = pBest->fHealth;
		if (!m_Choice.bHardLogged && !IsShieldIC(*pBest) && IsHardTarget(*pBest))
		{
			m_Choice.bHardLogged = true;
			Log(sId, "info", TargetFormat("target %s lost no health in %.0f s: a hard target, an easy AI comes first", pBest->sName.c_str(), kHardTime));
		}
		return;
	}
	const ThreatInfo* pOld = LTNULL;
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		if (m_Fight.aEnemies[i].sName == m_Choice.sName) pOld = &m_Fight.aEnemies[i];
	}
	std::string sWhy;
	if (m_Choice.sName.empty()) sWhy = "first target";
	else if (!pOld) sWhy = m_Choice.sName + " is gone";
	else if (IsHardTarget(*pOld) && EasyRival(*pOld)) sWhy = m_Choice.sName + " is a hard target" + (IsShieldIC(*pOld) ? " (shield IC)" : "") + " and waits";
	else sWhy = "a higher score";
	if (m_Choice.setPressing.count(pBest->sName)) sWhy += "; " + pBest->sName + " is pressing: " + PressReason(*pBest);
	if (IsHardTarget(*pBest)) sWhy += "; " + pBest->sName + " is a hard target" + (IsShieldIC(*pBest) ? " (shield IC)" : "") + ", no easy AI";
	if (pBest->fHealth > 0.0f && pBest->fHealth <= kQuickHealth) sWhy += TargetFormat("; health %.0f, a quick kill", pBest->fHealth);
	Log(sId, "info", TargetFormat("target %s -> %s at %.0f, health %.0f: ", m_Choice.sName.empty() ? "-" : m_Choice.sName.c_str(), pBest->sName.c_str(),
		pBest->fDist, pBest->fHealth) + sWhy);
	RecordDecision(sId, "target", RunRecorder::Format(",\"from\":%s,\"to\":%s,\"dist\":%.0f,\"hp\":%.0f,\"why\":%s", RunRecorder::Quote(m_Choice.sName).c_str(),
		RunRecorder::Quote(pBest->sName).c_str(), pBest->fDist, pBest->fHealth, RunRecorder::Quote(sWhy).c_str()));
	m_Choice.sName = pBest->sName;
	m_Choice.fSince = fNow;
	m_Choice.fHealth = pBest->fHealth;
	m_Choice.bHardLogged = false;
	m_Choice.nChanges++;
}

void CTestBot::UpdateDefendHurt()
{
	DefendGuard& g = m_DefendGuard;
	const float fNow = Now();
	const uint32 nHealth = g_pPlayerStats->GetHealth();
	const bool bHurt = g.nHealth > 0 && nHealth < g.nHealth;
	g.nHealth = nHealth;
	if (bHurt) g.bHurtPending = true;
	const Reply* pReply = g.nRequest ? GetReply(g.nRequest) : LTNULL;
	if (pReply && pReply->bDone)
	{
		g.nRequest = 0;
		std::istringstream in(pReply->sText);
		std::string sLine, sDamager;
		std::map<std::string, std::pair<LTVector, float> > mapPos;
		while (std::getline(in, sLine))
		{
			char szName[128] = "";
			int nType = 0;
			if (g.bAskedHurt && sscanf(sLine.c_str(), "L %127s %d", szName, &nType) == 2) sDamager = szName;
			LTVector vPos, vVel;
			float fHalf = 0.0f, fDist = 0.0f;
			if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f", szName, &vPos.x, &vPos.y, &vPos.z, &vVel.x, &vVel.y, &vVel.z, &fHalf, &fDist) == 9)
			{
				mapPos[szName] = std::make_pair(vPos, fDist);
			}
		}
		if (!sDamager.empty() && mapPos.count(sDamager))
		{
			g.sDamager = sDamager;
			g.fHurt = g.fAskedAt;
			g.bNewHit = true;
		}
		if (!g.sDamager.empty() && mapPos.count(g.sDamager))
		{
			g.vDamager = mapPos[g.sDamager].first;
			g.fDamagerDist = mapPos[g.sDamager].second;
		}
	}
	const bool bFollow = !g.sDamager.empty() && fNow - g.fHurt < kDefendHurtRecent && fNow - g.fAskedAt >= kDefendPoll;
	if (!g.nRequest && (g.bHurtPending || bFollow))
	{
		g.bAskedHurt = g.bHurtPending;
		g.bHurtPending = false;
		g.fAskedAt = fNow;
		g.nRequest = SendRequest("threats 5000");
	}
}

HOBJECT CTestBot::DefendDamagerObject() const
{
	const DefendGuard& g = m_DefendGuard;
	if (g.sDamager.empty() || Now() - g.fHurt >= kDefendHurtRecent) return LTNULL;
	HOBJECT hBest = LTNULL;
	float fBest = 128.0f;
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass != BAD || !pChar->GetServerObj() || DefendSkips(pChar)) continue;
		LTVector vChar;
		g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vChar);
		if (vChar.Dist(g.vDamager) < fBest)
		{
			fBest = vChar.Dist(g.vDamager);
			hBest = pChar->GetServerObj();
		}
	}
	return hBest;
}

HOBJECT CTestBot::DefendPreferDamager(Command& cmd, HOBJECT hTarget)
{
	// The option "only" (a boss) keeps its own target.
	if (HasArg(cmd.aArgs, "only")) return hTarget;
	DefendGuard& g = m_DefendGuard;
	HOBJECT hDamager = DefendDamagerObject();
	LTVector vAim;
	const bool bLine = hDamager && FindAimPoint(hDamager, vAim);
	if (g.bNewHit)
	{
		g.bNewHit = false;
		if (!bLine) g.aNoLineHits.push_back(g.fHurt);
	}
	if (!bLine || hDamager == hTarget) return hTarget;
	if (g.sLogged != g.sDamager || Now() - g.fLogged > 5.0f)
	{
		g.sLogged = g.sDamager;
		g.fLogged = Now();
		Log(cmd.sId, "info", TargetFormat("defend: %s hurt the player %.1f s ago at %.0f: it comes before the enemy nearest to the point", g.sDamager.c_str(), Now() - g.fHurt, g.fDamagerDist));
	}
	return hDamager;
}

bool CTestBot::DefendFightStep(Command& cmd, std::string& sResult, Status& eStatus)
{
	DefendGuard& g = m_DefendGuard;
	const float fNow = Now();
	if (cmd.nStage == 1 && g.fDefendStart != cmd.fStart)
	{
		g = DefendGuard();
		g.fDefendStart = cmd.fStart;
	}
	UpdateDefendHurt();
	if (g.bFighting)
	{
		std::string sFight;
		Status eFight = UpdateFight(g.fight, sFight);
		if (eFight == kRunning && fNow - g.fight.fStart > kDefendFightTimeout)
		{
			eFight = kFail;
			sFight = "timeout: " + sFight;
		}
		// After the time of the defence, the fight stops when nothing hurts the player, and before the command timeout.
		const bool bDefendOver = fNow - cmd.fStart >= m_Defend.fFor;
		if (eFight == kRunning && bDefendOver && fNow - g.fHurt > kDefendHurtRecent)
		{
			eFight = kOk;
			sFight = TargetFormat("the defence time is over and no hit for %.0f s: ", kDefendHurtRecent) + sFight;
		}
		else if (eFight == kRunning && fNow - cmd.fStart > cmd.fTimeout - 2.0f)
		{
			eFight = kOk;
			sFight = "the command timeout of the defence is near: " + sFight;
		}
		if (eFight == kRunning)
		{
			eStatus = kRunning;
			return true;
		}
		g.bFighting = false;
		g.fQuietUntil = fNow + kDefendFightQuiet;
		g.aNoLineHits.clear();
		ReleaseAll();
		Log(g.fight.sId, eFight == kOk ? "ok" : "fail", sFight);
		if (eFight == kFail)
		{
			sResult = "defend: the fight against the damager failed: " + sFight;
			eStatus = kFail;
			return true;
		}
		// The weapon of the defence comes back to the hand in the next frames.
		cmd.fStageTime = fNow - 10.0f;
		return false;
	}
	// A defence with a patch (the m04-03 node) keeps its post: a wave at the node fails the mission.
	if (HasArg(cmd.aArgs, "only") || HasArg(cmd.aArgs, "nofight") || m_Defend.bPatch || m_Defend.nWeapon < 0 || fNow < g.fQuietUntil) return false;
	while (!g.aNoLineHits.empty() && fNow - g.aNoLineHits.front() > kNoLineTime) g.aNoLineHits.erase(g.aNoLineHits.begin());
	const bool bNoShot = (float)g_pPlayerStats->GetEnergy() < ShotEnergy(m_Defend.nWeapon);
	const bool bRecent = !g.sDamager.empty() && fNow - g.fHurt < kDefendNoShotHurt;
	std::string sWhy;
	if (bRecent && bNoShot) sWhy = TargetFormat("%s hurt the player and the defence has no energy for a shot (energy %u)", g.sDamager.c_str(), g_pPlayerStats->GetEnergy());
	else if ((int)g.aNoLineHits.size() >= kNoLineHits) sWhy = TargetFormat("%s hurt the player %d times in %.0f s with no line of fire from the post", g.sDamager.c_str(), (int)g.aNoLineHits.size(), kNoLineTime);
	if (sWhy.empty()) return false;
	float fRadius = LTMAX(kDefendFightRadius, g.fDamagerDist + 200.0f);
	g.fight = Command();
	g.fight.sId = cmd.sId + "f";
	g.fight.sVerb = "fight";
	g.fight.aArgs.push_back(TargetFormat("%.0f", fRadius));
	g.fight.aArgs.push_back("nochase");
	g.fight.aArgs.push_back("minhealth");
	g.fight.aArgs.push_back("10");
	if (!m_Defend.sSkip.empty())
	{
		g.fight.aArgs.push_back("skip");
		g.fight.aArgs.push_back(m_Defend.sSkip);
	}
	g.fight.sLine = "fight";
	for (size_t i = 0; i < g.fight.aArgs.size(); ++i) g.fight.sLine += " " + g.fight.aArgs[i];
	g.fight.fStart = fNow;
	g.fight.fTimeout = kDefendFightTimeout;
	g.fight.fStageTime = fNow;
	g.bFighting = true;
	g.nFights++;
	m_Defend.hTarget = LTNULL;
	ReleaseAll();
	Log(g.fight.sId, "start", g.fight.sLine + " (defend: " + sWhy + ")");
	eStatus = kRunning;
	return true;
}

bool CTestBot::DefendFighting() const
{
	return m_bCurrent && m_Current.sVerb == "defend" && m_DefendGuard.bFighting;
}
