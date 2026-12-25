#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerStats.h"
#include "PlayerMgr.h"
#include <sstream>
#include <stdarg.h>
#include <stdio.h>
#include <strings.h>

// loot on|off (on by default): the bot takes the core dumps of dead enemies that give health or energy that it lacks, or
// items that it lacks. It looks after a fight (a fight command or a guard fight) and on the walks. A core dump loses
// 1 energy each second, its health falls with the energy, and it goes away 50 s after the death (CoreDump::Update).
// The detour is a "use" of the core dump. The bot skips a core dump that is far, on another floor, near a live enemy,
// worth too little at the arrival, or gone before the arrival. Each take and each skip has a log line.
namespace
{
	const float kLootReach		= 900.0f;	// the flat distance to a core dump
	const float kLootItemReach	= 400.0f;	// the flat distance to a core dump that gives only items: a long detour moves the timing of the script
	const float kLootFloor		= 100.0f;	// the height from the feet: another floor needs a long way
	const float kLootEnemyKeep	= 1500.0f;	// no live enemy this near the player or the core dump
	const float kLootSpeed		= 120.0f;	// the walk speed for the time to the core dump (speed walk is about 137)
	const float kLootPathFactor	= 1.3f;		// the walk path is longer than the straight line
	const float kLootPress		= 3.0f;		// the pose and the press
	const float kLootMinGain	= 5.0f;
	const float kLootPoll		= 1.0f;
	const float kLootAnswer		= 3.0f;		// the wait for the threats of the server
	const float kLootRequestRadius = 2500.0f;
	const float kThreatsFresh	= 0.6f;
	const int	kLootStops		= 2;		// a core dump that this many hits stopped is not tried again

	std::string LootFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	float LootFlat(const LTVector& a, const LTVector& b)
	{
		return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
	}

	bool LootSameName(const std::string& a, const std::string& b)
	{
		return strcasecmp(a.c_str(), b.c_str()) == 0;
	}
}

CTestBot::Status CTestBot::LootCommand(const std::vector<std::string>& a, std::string& sResult)
{
	if (a.size() != 1 || (a[0] != "on" && a[0] != "off"))
	{
		sResult = "usage: loot on|off";
		return kFail;
	}
	m_bLoot = a[0] == "on";
	sResult = m_bLoot ? LootFormat("loot on: after the fights and on the walks, the bot takes the core dumps within %.0f that give what it lacks", kLootReach) : "loot off";
	return kOk;
}

bool CTestBot::LootPick(const std::string& sId, const std::string& sThreats, std::string& sName, LTVector& vDump, std::string& sWhy)
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	const float fFeet = vPos.y - vDims.y;
	std::istringstream in(sThreats);
	std::string sLine;
	struct Enemy { std::string sName; LTVector vPos; bool bShoot; };
	std::vector<Enemy> aEnemies;
	struct Dump { std::string sName; LTVector vPos; float fHealth, fEnergy, fLeft; int nItems, nLacking; };
	std::vector<Dump> aDumps;
	std::string sFinder;
	while (std::getline(in, sLine))
	{
		char szName[128] = "", szClass[64] = "";
		LTVector v, vVel;
		float fHalf = 0.0f, fDist = 0.0f, fHealth = -1.0f, fEnergy = -1.0f, fLeft = -1.0f;
		int nLos = 0, nTargets = 0, nShoot = 0, nItems = 0, nLacking = 0, nSees = 0;
		if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d", szName, &v.x, &v.y, &v.z, &vVel.x, &vVel.y, &vVel.z, &fHalf, &fDist, &nLos, &nTargets, &nShoot) == 12)
		{
			Enemy e = { szName, v, nShoot != 0 };
			aEnemies.push_back(e);
		}
		else if (sscanf(sLine.c_str(), "F %127s %f %f %f %d %f", szName, &v.x, &v.y, &v.z, &nSees, &fHealth) == 6)
		{
			if (nSees && fHealth > 0.0f && sFinder.empty()) sFinder = szName;
		}
		else if (sscanf(sLine.c_str(), "H %127s %f %f %f %63s %f %f %d %d %f", szName, &v.x, &v.y, &v.z, szClass, &fHealth, &fEnergy, &nItems, &nLacking, &fLeft) == 10)
		{
			if (std::string(szClass) != "CoreDump") continue;
			Dump d = { szName, v, fHealth, fEnergy, fLeft, nItems, nLacking };
			aDumps.push_back(d);
		}
	}
	const float fLackHealth = (float)g_pPlayerStats->GetMaxHealth() - (float)g_pPlayerStats->GetHealth();
	const float fLackEnergy = (float)g_pPlayerStats->GetMaxEnergy() - (float)g_pPlayerStats->GetEnergy();
	float fBest = -1.0f;
	for (size_t i = 0; i < aDumps.size(); ++i)
	{
		const Dump& d = aDumps[i];
		if (m_setLootTried.count(m_sWorld + "/" + d.sName)) continue;
		const float fFlat = LootFlat(vPos, d.vPos);
		const float fTime = fFlat * kLootPathFactor / kLootSpeed + kLootPress;
		// The energy decays 1 a second; the health follows the share of the energy that is left.
		const float fEnergyThen = LTMAX(d.fEnergy - fTime, 0.0f);
		const float fHealthThen = d.fEnergy > 0.0f ? d.fHealth * fEnergyThen / d.fEnergy : 0.0f;
		const float fGainHealth = LTMIN(fHealthThen, fLackHealth), fGainEnergy = LTMIN(fEnergyThen, fLackEnergy);
		std::string sSkip;
		if (fGainHealth < kLootMinGain && fGainEnergy < kLootMinGain && d.nLacking <= 0)
		{
			// Not worth a line each poll: the player is full or the core dump is empty. Log it once per dump.
			sSkip = LootFormat("it gives health %.0f and energy %.0f at the arrival, the player lacks %.0f and %.0f, and no item that the player lacks", fHealthThen, fEnergyThen, fLackHealth, fLackEnergy);
		}
		else if (fFlat > kLootReach) sSkip = LootFormat("%.0f away (more than %.0f)", fFlat, kLootReach);
		else if (fGainHealth < kLootMinGain && fGainEnergy < kLootMinGain && fFlat > kLootItemReach)
			sSkip = LootFormat("it gives only items, %.0f away (more than %.0f)", fFlat, kLootItemReach);
		else if (fabsf(d.vPos.y - fFeet) > kLootFloor + 60.0f) sSkip = LootFormat("on another floor (%.0f from the feet)", d.vPos.y - fFeet);
		else if (d.fLeft >= 0.0f && d.fLeft < fTime + 2.0f) sSkip = LootFormat("it goes away in %.0f s, the walk takes about %.0f s", d.fLeft, fTime);
		else if (!sFinder.empty()) sSkip = "the Finder " + sFinder + " sees the player";
		else
		{
			for (size_t e = 0; e < aEnemies.size() && sSkip.empty(); ++e)
			{
				const Enemy& en = aEnemies[e];
				if (en.bShoot) sSkip = LootFormat("%s can shoot the player", en.sName.c_str());
				else if (en.vPos.Dist(d.vPos) < kLootEnemyKeep) sSkip = LootFormat("%s is alive %.0f from it", en.sName.c_str(), en.vPos.Dist(d.vPos));
				else if (en.vPos.Dist(vPos) < kLootEnemyKeep) sSkip = LootFormat("%s is alive %.0f from the player", en.sName.c_str(), en.vPos.Dist(vPos));
			}
		}
		if (!sSkip.empty())
		{
			// One line for each core dump and reason: the walks poll each second.
			std::string sKey = m_sWorld + "/" + d.sName + "/" + sSkip.substr(0, 24);
			if (!m_setLootLogged.count(sKey))
			{
				m_setLootLogged.insert(sKey);
				Log(sId, "info", LootFormat("loot: skip %s at %.0f: %s", d.sName.c_str(), fFlat, sSkip.c_str()));
			}
			continue;
		}
		const float fValue = fGainHealth + fGainEnergy + 50.0f * (float)d.nLacking - fFlat * 0.02f;
		if (fValue > fBest)
		{
			fBest = fValue;
			sName = d.sName;
			vDump = d.vPos;
			sWhy = LootFormat("%.0f away: health +%.0f (lacks %.0f), energy +%.0f (lacks %.0f), %d items that the player lacks, gone in %.0f s", fFlat, fGainHealth, fLackHealth, fGainEnergy, fLackEnergy, d.nLacking, d.fLeft);
		}
	}
	return fBest >= 0.0f;
}

bool CTestBot::StartLoot(int nMode, float fPausedSince, const std::string& sFightResult)
{
	// nMode 1: a walk stops for the loot, then goes on. nMode 2: a fight command ends after the loot.
	if (!m_bLoot || g_pPlayerMgr->IsPlayerDead() || !IsPlaying()) return false;
	m_nLootMode = nMode;
	m_fLootPaused = fPausedSince;
	m_sLootFightResult = sFightResult;
	m_LootCmd = Command();
	m_LootCmd.sId = m_Current.sId + "l";
	m_LootCmd.fStart = Now();
	m_nLootRequest = SendRequest(LootFormat("threats %.0f", kLootRequestRadius));
	m_bLootUse = false;
	m_bLootDetour = true;
	m_nLootTaken = 0;
	return true;
}

void CTestBot::UpdateLootWalk()
{
	// A walk leg with "straight" or "ready" is a precise move (a jump, a platform): no detour there.
	if (!m_bLoot || m_bLootDetour || !IsWalkStage(m_Current) || !IsPlaying() || g_pPlayerMgr->IsPlayerDead()) return;
	for (size_t i = 0; i < m_Current.aArgs.size(); ++i)
	{
		if (m_Current.aArgs[i] == "straight" || m_Current.aArgs[i] == "ready") return;
	}
	if (Now() - m_fLootPoll < kLootPoll) return;
	m_fLootPoll = Now();
	if (Now() - m_fEnergyThreatsTime > kThreatsFresh)
	{
		// No guard poll: one request of our own, read at the next poll.
		const Reply* pReply = m_nLootWalkRequest ? GetReply(m_nLootWalkRequest) : LTNULL;
		if (!pReply || !pReply->bDone)
		{
			if (!m_nLootWalkRequest) m_nLootWalkRequest = SendRequest(LootFormat("threats %.0f", kLootRequestRadius));
			return;
		}
		m_nLootWalkRequest = 0;
		m_sEnergyThreats = pReply->sText;
		m_fEnergyThreatsTime = Now();
	}
	std::string sName, sWhy;
	LTVector vDump;
	if (!LootPick(m_Current.sId, m_sEnergyThreats, sName, vDump, sWhy) || LootSameName(sName, m_Current.sTarget)) return;
	m_nLootMode = 1;
	m_fLootPaused = Now();
	m_sLootFightResult.clear();
	m_nLootTaken = 0;
	m_bLootDetour = true;
	StartLootUse(sName, vDump, sWhy, "on the walk of " + m_Current.sId);
}

void CTestBot::StartLootUse(const std::string& sName, const LTVector& vDump, const std::string& sWhy, const std::string& sWhen)
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	m_setLootTried.insert(m_sWorld + "/" + sName);
	std::string sId = m_Current.sId + "l";
	m_LootCmd = Command();
	m_LootCmd.sId = sId;
	m_LootCmd.sVerb = "use";
	m_LootCmd.aArgs.push_back(sName);
	const float fTimeout = 10.0f + LootFlat(vPos, vDump) * kLootPathFactor / kLootSpeed;
	m_LootCmd.aArgs.push_back("timeout");
	m_LootCmd.aArgs.push_back(LootFormat("%.0f", fTimeout));
	m_LootCmd.sLine = LootFormat("use %s timeout %.0f", sName.c_str(), fTimeout);
	m_nLootHealth = (int)g_pPlayerStats->GetHealth();
	m_nLootEnergy = (int)g_pPlayerStats->GetEnergy();
	// The detour is not an action of the script: a wait-for after the walk sees the messages since the walk started.
	uint32 nLastActionTotal = m_nLastActionTotal;
	size_t nLastStartMsgs = m_nLastStartMsgs;
	StartCommand(m_LootCmd);
	m_nLastActionTotal = nLastActionTotal;
	m_nLastStartMsgs = nLastStartMsgs;
	m_bLootUse = true;
	Log(sId, "info", LootFormat("loot: take %s %s (%s)", sName.c_str(), sWhy.c_str(), sWhen.c_str()));
	Log(sId, "start", m_LootCmd.sLine);
}

CTestBot::Status CTestBot::EndLoot(std::string& sResult)
{
	m_bLootDetour = false;
	m_bLootUse = false;
	if (m_nLootMode == 2)
	{
		sResult = m_sLootFightResult + (m_nLootTaken > 0 ? LootFormat("; loot: %d core dumps", m_nLootTaken) : "");
		return kOk;
	}
	RestartWalk(m_fLootPaused);
	return kRunning;
}

CTestBot::Status CTestBot::UpdateLootDetour(std::string& sResult)
{
	if (!m_bLootUse)
	{
		const Reply* pReply = GetReply(m_nLootRequest);
		if (!pReply || !pReply->bDone)
		{
			if (Now() - m_LootCmd.fStart < kLootAnswer) return kRunning;
			Log(m_LootCmd.sId, "info", "loot: no threats from the server in 3 s, no loot");
			return EndLoot(sResult);
		}
		m_nLootRequest = 0;
		std::string sName, sWhy;
		LTVector vDump;
		if (!LootPick(m_LootCmd.sId, pReply->sText, sName, vDump, sWhy)) return EndLoot(sResult);
		StartLootUse(sName, vDump, sWhy, m_nLootMode == 2 ? "after the fight " + m_Current.sId : "after the guard fight");
		return kRunning;
	}
	std::string sUse;
	Status eUse = UpdateCommand(m_LootCmd, sUse);
	if (eUse == kRunning && Now() - m_LootCmd.fStart > m_LootCmd.fTimeout)
	{
		eUse = kFail;
		sUse = "timeout: " + sUse;
	}
	if (eUse == kRunning) return kRunning;
	ReleaseAll();
	Log(m_LootCmd.sId, eUse == kOk ? "ok" : "fail", sUse);
	Log(m_LootCmd.sId, "info", LootFormat("loot: %s %s: health %d -> %u, energy %d -> %u", eUse == kOk ? "took" : "failed to take", m_LootCmd.aArgs[0].c_str(),
		m_nLootHealth, g_pPlayerStats->GetHealth(), m_nLootEnergy, g_pPlayerStats->GetEnergy()));
	if (eUse == kOk) m_nLootTaken++;
	// The next core dump: one more look at the server list.
	m_bLootUse = false;
	m_LootCmd.fStart = Now();
	m_nLootRequest = SendRequest(LootFormat("threats %.0f", kLootRequestRadius));
	return kRunning;
}

void CTestBot::StopLoot(const std::string& sWhy)
{
	// A guard fight or a retreat took over the walk: the loot ends, and a fight command ends with its own result.
	if (!m_bLootDetour) return;
	Log(m_LootCmd.sId, "info", "loot: stopped, " + sWhy);
	// The core dump keeps its items: a permission set that a bin needs can be one of them (m02-03 ArchiveBin07).
	if (m_bLootUse && !m_LootCmd.aArgs.empty())
	{
		const std::string sKey = m_sWorld + "/" + m_LootCmd.aArgs[0];
		if (++m_mapLootStops[sKey] < kLootStops) m_setLootTried.erase(sKey);
	}
	m_bLootDetour = false;
	m_bLootUse = false;
	if (m_nLootMode == 2) m_bLootFinish = true;
}
