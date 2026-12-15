#include "Stdafx.h"
#include "TestBot.h"
#include "CharacterFX.h"
#include "ClientWeaponSuffusion.h"
#include "ClientWeaponMgr.h"
#include "ClientWeaponDisc.h"
#include "PlayerMgr.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// fight only <name>: the fight takes only this AI as a target and chases only it. The other enemies stay threats: the
// fight still dodges them, takes cover from them and counts them. m05-01: the Seeker stays down while the resource hogs
// live (hogcounter), so the fight must not kill the hogs before the Seeker. A name that ends with '*' is a prefix
// (only hog*). The fight ends when no AI of the name is on the server.
//
// The shelf: the fight does not take as a target an AI that cannot take damage now.
// - m05-01: in HumanSeekerHitchDown the Seeker is under the floor (the SETDIMS model key) and no shot reaches it.
// - fight shelf <s>: an AI that loses no health in s seconds as the target in sight is left for kShelfTime s. It is an
//   option: an IC that blocks the discs also loses no health for a time.
namespace
{
	const float kShelfTime = 10.0f;
	const float kOnlyMissing = 8.0f;
	const char* const kUnhittableStates[] = { "HumanSeekerHitchDown" };

	std::string FocusFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	std::string FocusLower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	// A rule that ends with '*' is a prefix of the ModelButes name.
	bool ModelMatches(const std::string& sRule, CCharacterFX* pChar)
	{
		if (sRule.empty() || !pChar) return false;
		const char* szModel = g_pModelButeMgr->GetModelName(pChar->GetModelId());
		std::string sModel = FocusLower(szModel ? szModel : "");
		if (sRule[sRule.size() - 1] == '*') return sModel.compare(0, sRule.size() - 1, sRule, 0, sRule.size() - 1) == 0;
		return sModel == sRule;
	}

	bool UnhittableState(const std::string& sState)
	{
		for (size_t i = 0; i < sizeof(kUnhittableStates) / sizeof(kUnhittableStates[0]); ++i)
		{
			if (sState == kUnhittableStates[i]) return true;
		}
		return false;
	}
}

void CTestBot::ParseFocusOption(const std::vector<std::string>& a)
{
	m_Fight.sOnly.clear();
	m_Fight.sSkip.clear();
	m_Fight.fShelfAim = 0.0f;
	for (size_t i = 0; i + 1 < a.size(); ++i)
	{
		if (FocusLower(a[i]) == "only") m_Fight.sOnly = FocusLower(a[i + 1]);
		if (FocusLower(a[i]) == "shelf") m_Fight.fShelfAim = (float)atof(a[i + 1].c_str());
		if (FocusLower(a[i]) == "skip") m_Fight.sSkip = FocusLower(a[i + 1]);
	}
}

bool CTestBot::FocusNameMatches(const std::string& sName) const
{
	const std::string& s = m_Fight.sOnly;
	if (s.empty()) return true;
	std::string sLower = FocusLower(sName);
	if (s[s.size() - 1] == '*') return sLower.compare(0, s.size() - 1, s, 0, s.size() - 1) == 0;
	return sLower == s;
}

bool CTestBot::FocusAllows(const ThreatInfo* pThreat) const
{
	if (pThreat)
	{
		if (UnhittableState(pThreat->sState)) return false;
		std::map<std::string, FocusShelf>::const_iterator it = m_Fight.mapShelf.find(pThreat->sName);
		if (it != m_Fight.mapShelf.end() && it->second.fUntil > Now()) return false;
	}
	if (m_Fight.sOnly.empty()) return true;
	return pThreat && FocusNameMatches(pThreat->sName);
}

void CTestBot::UpdateFocus(const std::string& sId, const ThreatInfo* pTarget)
{
	const float fNow = Now();
	const float fStep = m_Fight.fShelfUpdate < 0.0f ? 0.0f : LTMIN(fNow - m_Fight.fShelfUpdate, 0.5f);
	m_Fight.fShelfUpdate = fNow;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		const ThreatInfo& e = m_Fight.aEnemies[t];
		FocusShelf& s = m_Fight.mapShelf[e.sName];
		if (s.fHealth < 0.0f || e.fHealth < s.fHealth - 0.01f) s.fAimed = 0.0f;
		s.fHealth = e.fHealth;
		if (UnhittableState(e.sState) && !m_Fight.mapLogged["unhittable " + e.sName + e.sState])
		{
			m_Fight.mapLogged["unhittable " + e.sName + e.sState] = true;
			Log(sId, "info", FocusFormat("AI %s is in %s: no shot reaches it, the fight does not target it", e.sName.c_str(), e.sState.c_str()));
		}
	}
	if (m_Fight.fShelfAim <= 0.0f || !pTarget || !pTarget->bLos) return;
	FocusShelf& s = m_Fight.mapShelf[pTarget->sName];
	s.fAimed += fStep;
	if (s.fAimed < m_Fight.fShelfAim) return;
	s.fAimed = 0.0f;
	s.fUntil = fNow + kShelfTime;
	Log(sId, "info", FocusFormat("AI %s lost no health in %.0f s as the target in sight (health %.0f, state %s): the fight leaves it for %.0f s",
		pTarget->sName.c_str(), m_Fight.fShelfAim, pTarget->fHealth, pTarget->sState.c_str(), kShelfTime));
}

CTestBot::Status CTestBot::FocusEndsFight(std::string& sResult)
{
	if (m_Fight.sOnly.empty() || !m_Fight.bThreatAnswer) return kRunning;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		if (FocusNameMatches(m_Fight.aEnemies[t].sName))
		{
			m_Fight.bOnlySeen = true;
			return kRunning;
		}
	}
	if (m_Fight.bOnlySeen)
	{
		sResult = FocusFormat("no AI %s is left on the server", m_Fight.sOnly.c_str());
		return kOk;
	}
	if (Now() - m_Fight.fStartTime > kOnlyMissing)
	{
		sResult = FocusFormat("no AI %s on the server in %.0f s", m_Fight.sOnly.c_str(), kOnlyMissing);
		return kFail;
	}
	return kRunning;
}

// defend skip <model>: the defence does not shoot the characters of this model (ModelButes name; prefix with '*').
// m05-01: the Seeker under the floor takes no hit, and the defence has no server state to see it.
bool CTestBot::DefendSkips(CCharacterFX* pChar) const
{
	return ModelMatches(m_Defend.sSkip, pChar);
}

// fight skip <model>: the fight drops the AIs of this model from its enemies: no target, no chase, no stall, and the
// fight can end while they live. m09-01: two Data Wraiths wait out of sight near the DS2.End pad in HumanChase.
// The server threat line has no model: the client character nearest to the threat position gives it.
bool CTestBot::FightSkips(const ThreatInfo& t)
{
	if (m_Fight.sSkip.empty()) return false;
	CCharacterFX* pNearest = LTNULL;
	float fNearest = 96.0f;
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || !pChar->GetServerObj()) continue;
		LTVector vChar;
		g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vChar);
		float fDist = vChar.Dist(t.vPos);
		if (fDist < fNearest)
		{
			fNearest = fDist;
			pNearest = pChar;
		}
	}
	if (!ModelMatches(m_Fight.sSkip, pNearest)) return false;
	if (!m_Fight.mapLogged["skip " + t.sName])
	{
		m_Fight.mapLogged["skip " + t.sName] = true;
		Log(m_bCurrent ? m_Current.sId : "-", "info", FocusFormat("AI %s is a %s: the fight skips it", t.sName.c_str(), m_Fight.sSkip.c_str()));
	}
	return true;
}

// fire at <character>: the server tells whether the target can take damage now (TestBotServer.cpp, "hittable" and
// "immune"). With "immune wait" the press waits until it can: m05-01, the Seeker under the ground takes no damage, and
// each Suffusion shot costs energy (probe p1: 8 shots, 0 damage, 105 energy). The result gives the health of the target
// before and after the shot, so that a log shows the shots with no damage.
namespace
{
	const float kTargetPoll		= 0.25f;	// game seconds between two requests of the target state
	const float kDamageDelay	= 0.4f;		// the health after a shot is read this long after the release
	const float kDiscDamageDelay	= 1.2f;		// a disc flies: its hit comes later
	const float kChargeKeep		= 10.0f;	// the longest time that a charge waits for the target after the given hold

	float JsonFloat(const std::string& s, const char* szKey, float fMissing)
	{
		size_t n = s.find(std::string("\"") + szKey + "\":");
		if (n == std::string::npos) return fMissing;
		return (float)atof(s.c_str() + n + strlen(szKey) + 3);
	}

	std::string JsonText(const std::string& s, const char* szKey)
	{
		std::string sKey = std::string("\"") + szKey + "\":\"";
		size_t n = s.find(sKey);
		if (n == std::string::npos) return "";
		n += sKey.size();
		return s.substr(n, s.find('"', n) - n);
	}
}

// Why a shot at the character would do no damage now, or an empty text. A character is under the ground, or the server
// finds no clear line from the eye of the player to it (m05-01 baseline B1: 8 of 21 Suffusion shots did no damage).
// An object that is not a character has no "hittable" field and no hold.
std::string CTestBot::TargetHoldReason(const std::string& s) const
{
	if (s.find("\"hittable\":") == std::string::npos) return "";
	if (s.find("\"hittable\":false") != std::string::npos) return "cannot take damage now (" + JsonText(s, "immune") + ")";
	// The projectile line, as peek tests it: "los" stops at invisible surfaces, which a projectile goes through.
	const std::string sLine = JsonText(s, "fireline");
	if (sLine.compare(0, 4, "wall") == 0) return "is out of the line of fire (" + sLine + ")";
	return "";
}

CTestBot::Status CTestBot::FireWhenHittable(Command& cmd, float fNow)
{
	if (cmd.nFireCheck >= 2) return kOk;
	const Reply* pReply = cmd.nObjRequest ? GetReply(cmd.nObjRequest) : LTNULL;
	if (!cmd.nObjRequest)
	{
		cmd.nObjRequest = SendRequest("obj " + cmd.sTarget);
		cmd.fObjAsked = fNow;
		return kRunning;
	}
	if (!pReply || !pReply->bDone || fNow - cmd.fObjAsked < kTargetPoll) return kRunning;
	const std::string& s = pReply->sText;
	std::string sImmune = JsonText(s, "immune");
	bool bImmune = s.find("\"hittable\":false") != std::string::npos;
	std::string sWhy = TargetHoldReason(s);
	if (!sWhy.empty() && m_bImmuneWait)
	{
		if (cmd.fImmuneSince < 0.0f || sWhy != cmd.sHoldWhy)
		{
			if (cmd.fImmuneSince < 0.0f) cmd.fImmuneSince = fNow;
			cmd.sHoldWhy = sWhy;
			Log(cmd.sId, "info", FocusFormat("holds fire: %s %s", cmd.sTarget.c_str(), sWhy.c_str()));
		}
		cmd.fStageTime = fNow;
		cmd.nObjRequest = SendRequest("obj " + cmd.sTarget);
		cmd.fObjAsked = fNow;
		return kRunning;
	}
	if (bImmune) Log(cmd.sId, "info", FocusFormat("immune fire: fires at %s, which cannot take damage now (%s)", cmd.sTarget.c_str(), sImmune.c_str()));
	if (cmd.fImmuneSince >= 0.0f) Log(cmd.sId, "info", FocusFormat("the hold on %s ends after %.1f s", cmd.sTarget.c_str(), fNow - cmd.fImmuneSince));
	cmd.fHealthBefore = JsonFloat(s, "health", -1.0f);
	cmd.nFireCheck = 2;
	cmd.fStageTime = fNow;
	return kOk;
}

CTestBot::Status CTestBot::FireDamageResult(Command& cmd, float fNow, std::string& sResult)
{
	if (cmd.fHealthBefore < 0.0f) return kOk;
	if (cmd.fImmuneSince >= 0.0f) sResult += FocusFormat(" after a hold of %.1f s", cmd.fStageTime - cmd.fImmuneSince);
	if (cmd.nFireCheck == 2)
	{
		cmd.nFireCheck = 3;
		cmd.fObjAsked = fNow;
		return kRunning;
	}
	if (cmd.nFireCheck == 3)
	{
		CClientWeaponMgr* pWeaponMgr = g_pPlayerMgr->GetClientWeaponMgr();
		const bool bDisc = pWeaponMgr && dynamic_cast<CClientWeaponDisc*>(pWeaponMgr->GetCurrentClientWeapon());
		if (fNow - cmd.fObjAsked < (bDisc ? kDiscDamageDelay : kDamageDelay)) return kRunning;
		cmd.nObjRequest = SendRequest("obj " + cmd.sTarget);
		cmd.nFireCheck = 4;
		return kRunning;
	}
	const Reply* pReply = GetReply(cmd.nObjRequest);
	if (!pReply || !pReply->bDone) return kRunning;
	const std::string& s = pReply->sText;
	if (s.find("\"exists\":true") == std::string::npos)
	{
		sResult += FocusFormat(": health %.0f before, then the target is gone", cmd.fHealthBefore);
		return kOk;
	}
	float fAfter = JsonFloat(s, "health", cmd.fHealthBefore);
	if (fAfter < cmd.fHealthBefore)
		sResult += FocusFormat(": health %.0f -> %.0f, damage %.0f", cmd.fHealthBefore, fAfter, cmd.fHealthBefore - fAfter);
	else
		sResult += FocusFormat(": health %.0f, no damage", fAfter);
	return kOk;
}

// The Suffusion fires at the release of the key. If the target goes under the ground in the charge (the Seeker moves
// from its hitch node to a vantage node under the ground), the bot keeps the charge until the target comes up.
bool CTestBot::FireChargeWaits(Command& cmd, float fNow)
{
	if (!m_bImmuneWait || cmd.fHealthBefore < 0.0f || cmd.nFireCheck >= 3) return false;
	CClientWeaponMgr* pWeaponMgr = g_pPlayerMgr->GetClientWeaponMgr();
	if (!pWeaponMgr || !dynamic_cast<CClientWeaponSuffusion*>(pWeaponMgr->GetCurrentClientWeapon())) return false;
	if (cmd.fChargeSince < 0.0f) cmd.fChargeSince = fNow;
	if (fNow - cmd.fChargeSince > kChargeKeep)
	{
		Log(cmd.sId, "info", FocusFormat("releases the charge: %s stayed unable to take damage for %.0f s", cmd.sTarget.c_str(), kChargeKeep));
		return false;
	}
	if (cmd.nChargeCheck == 0)
	{
		cmd.nObjRequest = SendRequest("obj " + cmd.sTarget);
		cmd.nChargeCheck = 1;
		return true;
	}
	const Reply* pReply = GetReply(cmd.nObjRequest);
	if (!pReply || !pReply->bDone) return true;
	const std::string& s = pReply->sText;
	std::string sWhy = TargetHoldReason(s);
	if (sWhy.empty())
	{
		if (cmd.nChargeCheck == 2) Log(cmd.sId, "info", FocusFormat("the charge goes at %s after %.1f s more", cmd.sTarget.c_str(), fNow - cmd.fChargeSince));
		return false;
	}
	if (cmd.nChargeCheck == 1 || sWhy != cmd.sHoldWhy) Log(cmd.sId, "info", FocusFormat("keeps the charge: %s %s", cmd.sTarget.c_str(), sWhy.c_str()));
	cmd.sHoldWhy = sWhy;
	cmd.nChargeCheck = 2;
	cmd.nObjRequest = SendRequest("obj " + cmd.sTarget);
	return true;
}

bool CTestBot::StartCarryCharge(const std::string& sId, float fNow)
{
	if (m_bCarryCharge) return true;
	CClientWeaponMgr* pWeaponMgr = g_pPlayerMgr->GetClientWeaponMgr();
	if (!pWeaponMgr || !dynamic_cast<CClientWeaponSuffusion*>(pWeaponMgr->GetCurrentClientWeapon()))
	{
		Log(sId, "info", "charge: the current weapon is not the Suffusion, no charge");
		return false;
	}
	m_bCarryCharge = true;
	m_fCarryChargeStart = fNow;
	Log(sId, "info", "charge: the fire key stays down until the next fire releases it");
	return true;
}
