#include "Stdafx.h"
#include "TestBot.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "PlayerMgr.h"
#include "PlayerStats.h"

// Two fight rules that send the player to cover and not into the fire:
// - The Finder wall rule. The server can see a clear line from a Finder to the eye of the player, but the disc hits a
//   wall (a world model) short of it (m04-02 ArchiveBin03, campaign-b3 chain7: 9 throws, 8 wall hits about 550 short
//   of Finder01, 125 health lost in 12 s). After two such misses the Finder is not a target from that stand point while
//   it stays at its place. The fight then has no line of fire back, and its cover rule or a retreat takes the player
//   out of the sight of the Finder.
// - No walk into a group. A fight without chase walks to a shooter that it cannot target. A walk to a shooter with
//   another IC near it, where one of them is a shield IC, goes into the fire of both (m04-01 ArchiveBin03, campaign-b3
//   chain8: 90 health lost in 3.5 s on the walk).
namespace
{
	const float kWallMissShort		= 150.0f;	// a disc impact this far from the Finder is a miss on a wall
	const float kWallShotRecent		= 3.0f;		// an impact this long after the throw belongs to the throw
	const int	kWallMisses			= 2;
	const float kWalledReach		= 150.0f;	// the rule holds while the player and the Finder stay this near their places
	const float kGroupReach			= 900.0f;	// an IC this near the shooter takes part in the fire on the walk

	std::string CoverFormat(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	float FlatDistance(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

bool CTestBot::FinderBurstNow() const
{
	for (const Finder& fi : m_Fight.aFinders)
	{
		if (fi.fHealth > 0.0f && FinderBursts(fi.sName)) return true;
	}
	return false;
}

// The nearest cover node where no Finder hit the player, or -1.
int CTestBot::NearestCover(const LTVector& vPos) const
{
	const float kSameNode = 1.0f;
	int nBest = -1;
	for (size_t i = 0; i < m_Fight.aCover.size(); ++i)
	{
		bool bBad = false;
		for (const LTVector& vBad : m_Fight.aCoverBad) bBad = bBad || vBad.Dist(m_Fight.aCover[i]) < kSameNode;
		if (!bBad && (nBest < 0 || m_Fight.aCover[i].Dist(vPos) < m_Fight.aCover[nBest].Dist(vPos))) nBest = (int)i;
	}
	return nBest;
}

// With a short weapon in the hand (the PRod), a walk away from a near IC only turns the back: the IC follows as fast as
// the player walks, and its disc flies farther than the weapon reaches.
bool CTestBot::CloseAttackerNear(const LTVector& vPos, float fWeaponRange) const
{
	const float kCloseAttacker = 300.0f, kShortWeapon = 200.0f;
	if (HasDisc() || fWeaponRange <= 0.0f || fWeaponRange > kShortWeapon || (float)g_pPlayerStats->GetEnergy() <= m_fEnergyReserve) return false;
	for (const ThreatInfo& e : m_Fight.aEnemies)
	{
		if ((e.nClass == kWeaponMelee || e.bCanShoot || e.bTargetsPlayer) && e.fHealth > 0.0f && !e.bStuckBlock && e.vPos.Dist(vPos) < kCloseAttacker) return true;
	}
	return false;
}

void CTestBot::NoteFinderWallMiss(const LTVector& vImpact)
{
	if (m_Fight.sFinderShot.empty() || Now() - m_Fight.fLastShot > kWallShotRecent) return;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i)
	{
		const Finder& fi = m_Fight.aFinders[i];
		if (fi.sName != m_Fight.sFinderShot) continue;
		float fShort = vImpact.Dist(fi.vPos);
		if (fShort < kWallMissShort) return;
		// An impact beyond the Finder on the throw line is a miss that flew past it, not a wall in the way
		// (m03-01 r17: two discs past a moving bfin04 started the rule, then 124 health lost with no throw).
		LTVector vLine = fi.vPos - m_Fight.vFinderShotFrom;
		float fLine = vLine.MagSqr();
		if (fLine > 1.0f && (vImpact - m_Fight.vFinderShotFrom).Dot(vLine) >= fLine)
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", CoverFormat("the disc flew past the Finder %s (impact %.0f from it, beyond it): a miss, not a wall", fi.sName.c_str(), fShort));
			m_Fight.sFinderShot.clear();
			return;
		}
		int& nMisses = m_Fight.mapFinderWallMisses[fi.sName];
		nMisses++;
		m_Fight.mapFinderWalledFrom[fi.sName] = m_Fight.vFinderShotFrom;
		m_Fight.mapFinderWalledAt[fi.sName] = fi.vPos;
		if (nMisses == kWallMisses)
		{
			m_Fight.fFinderWalledSince = Now();
			Log(m_bCurrent ? m_Current.sId : "-", "info", CoverFormat("the disc hit a wall %.0f short of the Finder %s %d times: no throw at it from here while it stays there (Finder wall rule)",
				fShort, fi.sName.c_str(), nMisses));
		}
		m_Fight.sFinderShot.clear();
		return;
	}
}

bool CTestBot::FinderWalled(const std::string& sId, const Finder& fi, const LTVector& vPos)
{
	std::map<std::string, int>::iterator it = m_Fight.mapFinderWallMisses.find(fi.sName);
	if (it == m_Fight.mapFinderWallMisses.end() || it->second < kWallMisses) return false;
	if (FlatDistance(vPos, m_Fight.mapFinderWalledFrom[fi.sName]) > kWalledReach || fi.vPos.Dist(m_Fight.mapFinderWalledAt[fi.sName]) > kWalledReach)
	{
		// A new stand point or a new place of the Finder: the disc can reach it again.
		it->second = 0;
		Log(sId, "info", CoverFormat("the Finder %s or the player moved: the Finder wall rule for it ends", fi.sName.c_str()));
		return false;
	}
	return true;
}

std::string CTestBot::WalledFinderHits() const
{
	// A walled Finder that hit the player in the last 1.5 s, or empty.
	const float kHitRecent = 1.5f;
	for (std::map<std::string, int>::const_iterator it = m_Fight.mapFinderWallMisses.begin(); it != m_Fight.mapFinderWallMisses.end(); ++it)
	{
		if (it->second < kWallMisses) continue;
		std::map<std::string, float>::const_iterator itHit = m_Fight.mapFinderHit.find(it->first);
		if (itHit != m_Fight.mapFinderHit.end() && Now() - itHit->second < kHitRecent) return it->first;
	}
	return std::string();
}

bool CTestBot::ShooterWalkIntoGroup(const std::string& sId, const ThreatInfo& shooter)
{
	const ThreatInfo* pOther = LTNULL;
	int nOthers = 0;
	bool bShield = IsShieldIC(shooter);
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		if (e.sName == shooter.sName || e.bStuckBlock || e.fHealth <= 0.0f || e.vPos.Dist(shooter.vPos) > kGroupReach) continue;
		if (!e.bCanShoot && !IsShieldIC(e) && e.nClass != kWeaponDisc) continue;
		nOthers++;
		bShield = bShield || IsShieldIC(e);
		if (!pOther) pOther = &e;
	}
	if (!pOther || (!bShield && nOthers < 2)) return false;
	std::string sKey = "group walk " + shooter.sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		Log(sId, "info", CoverFormat("no walk to %s for a line of fire: %d more ICs within %.0f of it (%s at %.0f from it)%s; the walk would go into the fire of all of them",
			shooter.sName.c_str(), nOthers, kGroupReach, pOther->sName.c_str(), pOther->vPos.Dist(shooter.vPos), bShield ? ", with a shield IC" : ""));
	}
	return true;
}

bool CTestBot::HurtOnlyWait(const std::string& sVerb) const
{
	// A wait under the guard, and each wait-for, react only to a hit by an enemy: an enemy that can shoot does not stop a
	// wait for a cinematic or a trigger. m04-02 campaign-b4 a2b: ICs hit the player 7 times in a "wait-for object exitww
	// visible", with no reaction, until the death.
	return sVerb == "wait-for" || (m_bGuard && sVerb == "wait");
}

// A Finder burst: hits that follow each other within kBurstGap. m03-01 p97c: at the stand point Finder08 (2770 away) hit
// 9 times in 6 s (61 health) while the disc hit a wall 120 in front of the player; the server line to the eye was clear.
namespace
{
	const float kBurstGap	= 1.5f;	// a hit this soon after the last one belongs to the same burst
	const int	kBurstHits	= 3;	// this many hits in one burst: the disc does not stop that Finder from here
}

void CTestBot::NoteFinderBurstHit(const std::string& sName)
{
	std::pair<int, float>& burst = m_Fight.mapFinderBurst[sName];
	std::map<std::string, float>::const_iterator itLast = m_Fight.mapFinderBurstLast.find(sName);
	if (itLast == m_Fight.mapFinderBurstLast.end() || Now() - itLast->second > kBurstGap) burst = std::make_pair(0, Now());
	burst.first++;
	m_Fight.mapFinderBurstLast[sName] = Now();
}

bool CTestBot::FinderBursts(const std::string& sName) const
{
	std::map<std::string, std::pair<int, float> >::const_iterator it = m_Fight.mapFinderBurst.find(sName);
	std::map<std::string, float>::const_iterator itLast = m_Fight.mapFinderBurstLast.find(sName);
	return it != m_Fight.mapFinderBurst.end() && itLast != m_Fight.mapFinderBurstLast.end() && it->second.first >= kBurstHits && Now() - itLast->second < kBurstGap;
}

// hide <ai> <x> <y> <z>... [until <object> <state>] [for <s>] [eye <y>] [keep <units>] [charge]
// peek <ai> <x> <y> <z>... [eye <y>] [keep <units>] [charge]
// hide walks to the nearest of the floor points where no clear line goes from the eye of the AI to the body of the player,
// and stays there until the object state comes or for the time. peek walks to the nearest point with a clear line from the
// eye of the player to the centre of the AI (the line of "fire at"), and ends there. Each 0.4 s the bot asks the server for the AI (obj) and for the lines (fireline) to each point and to the feet, and
// changes its point when the AI moves. m05-01: the Seeker shoots a hitscan beam from about 280 above the floor, and it
// moves from one vantage node to another under the ground; the level puts cover nodes around 4 low blocks.
// - eye <y>: the height of the eye of the AI when it is under the ground (default: its centre plus 0.7 of its half height).
// - keep <units>: no point nearer than this (flat) to the AI (default 600: the head aura of the Seeker kills within 494).
// - charge: the fire key of the Suffusion goes down and stays down until the next fire releases it. The charge then
//   counts from here: a player charges in cover and steps out only to release.
namespace
{
	const float kHidePoll		= 0.4f;
	const float kHideAt			= 40.0f;	// the player stands at a point within this flat distance
	const int	kHideLines		= 4;		// the lines from the eye to the head, the centre and the two sides of the body
	const float kPeekEye		= 94.0f;	// the eye of the player above its feet
	const float kFleeMargin		= 80.0f;	// a flee walk ends this far beyond the keep distance
	const int	kPeekTries		= 15;		// peek fails after this many answers with no point in the line of sight

	bool ReadHidePoint(const std::vector<std::string>& a, size_t i, LTVector& v)
	{
		if (i + 3 > a.size()) return false;
		for (size_t k = i; k < i + 3; ++k)
		{
			const char* sz = a[k].c_str();
			if (!*sz || (!isdigit((unsigned char)*sz) && *sz != '-')) return false;
		}
		v = LTVector((float)atof(a[i].c_str()), (float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()));
		return true;
	}

	float HideFlat(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}

	bool HideJsonVector(const std::string& s, const char* szKey, LTVector& v)
	{
		size_t n = s.find(std::string("\"") + szKey + "\":[");
		if (n == std::string::npos) return false;
		return sscanf(s.c_str() + n + strlen(szKey) + 4, "%f,%f,%f", &v.x, &v.y, &v.z) == 3;
	}
}

CTestBot::Status CTestBot::UpdateHide(Command& cmd, std::string& sResult)
{
	Hide& h = m_Hide;
	const std::vector<std::string>& a = cmd.aArgs;
	const bool bPeek = cmd.sVerb == "peek";
	float fNow = Now();
	if (cmd.nStage == 0)
	{
		h = Hide();
		if (a.empty())
		{
			sResult = "needs an AI and floor points: " + cmd.sVerb + " <ai> <x> <y> <z>... [until <object> <state>] [for <s>] [eye <y>] [keep <units>] [charge]";
			return kFail;
		}
		h.sAI = a[0];
		for (size_t i = 1; i < a.size();)
		{
			LTVector v;
			std::string sKey = a[i];
			for (size_t k = 0; k < sKey.size(); ++k) sKey[k] = (char)tolower((unsigned char)sKey[k]);
			if (ReadHidePoint(a, i, v))
			{
				h.aPoints.push_back(v);
				i += 3;
			}
			else if (!bPeek && sKey == "until" && i + 2 < a.size())
			{
				h.sObject = a[i + 1];
				h.sState = a[i + 2];
				i += 3;
			}
			else if (!bPeek && sKey == "for" && i + 1 < a.size()) { h.fFor = (float)atof(a[i + 1].c_str()); i += 2; }
			else if (sKey == "eye" && i + 1 < a.size()) { h.fEye = (float)atof(a[i + 1].c_str()); h.bEye = true; i += 2; }
			else if (sKey == "keep" && i + 1 < a.size()) { h.fKeep = (float)atof(a[i + 1].c_str()); i += 2; }
			else if (sKey == "charge") { h.bCharge = true; i += 1; }
			else
			{
				sResult = "unknown option " + a[i];
				return kFail;
			}
		}
		if (h.aPoints.empty())
		{
			sResult = "needs at least one floor point";
			return kFail;
		}
		if (!bPeek && h.sObject.empty() && h.fFor <= 0.0f)
		{
			sResult = "needs an end: until <object> <state> or for <s>";
			return kFail;
		}
		h.nHealthStart = g_pPlayerStats->GetHealth();
		h.nTarget = -1;
		cmd.fTimeout = LTMAX(cmd.fTimeout, h.fFor + 30.0f);
		cmd.nStage = 1;
	}
	if (g_pPlayerMgr->IsPlayerDead())
	{
		sResult = CoverFormat("the player died, %d moves", h.nMoves);
		return kFail;
	}
	if (h.bCharge && !StartCarryCharge(cmd.sId, fNow)) h.bCharge = false;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFeet(vPos.x, vPos.y - vDims.y, vPos.z);
	std::string sSummary = CoverFormat("%d moves, %.0f s seen, health %u -> %u", h.nMoves, h.fSeenTime, h.nHealthStart, g_pPlayerStats->GetHealth());

	// The end of a hide: the object state, or the time.
	if (!bPeek && !h.sObject.empty())
	{
		const Reply* pEnd = h.nEndRequest ? GetReply(h.nEndRequest) : LTNULL;
		if (pEnd && pEnd->bDone)
		{
			h.nEndRequest = 0;
			const std::string& s = pEnd->sText;
			bool bExists = s.find("\"exists\":true") != std::string::npos;
			const std::string& w = h.sState;
			bool bMatch = (w == "gone" && !bExists) || (w == "exists" && bExists)
				|| (w == "hittable" && bExists && s.find("\"hittable\":true") != std::string::npos)
				|| (w == "immune" && bExists && s.find("\"hittable\":false") != std::string::npos)
				|| (w == "dead" && (!bExists || s.find("\"dead\":true") != std::string::npos))
				|| (w == "visible" && bExists && s.find("\"visible\":true") != std::string::npos)
				|| (w == "hidden" && bExists && s.find("\"visible\":false") != std::string::npos);
			if (bMatch)
			{
				ReleaseAll();
				sResult = CoverFormat("%s %s after %.1f s at (%.0f %.0f %.0f), %s", h.sObject.c_str(), w.c_str(), fNow - cmd.fStart, vFeet.x, vFeet.y, vFeet.z, sSummary.c_str());
				return kOk;
			}
		}
		if (!h.nEndRequest && fNow - h.fEndPoll >= kHidePoll)
		{
			h.nEndRequest = SendRequest("obj " + h.sObject);
			h.fEndPoll = fNow;
		}
	}
	else if (!bPeek && fNow - cmd.fStart >= h.fFor)
	{
		ReleaseAll();
		sResult = CoverFormat("%.0f s at (%.0f %.0f %.0f), %s", h.fFor, vFeet.x, vFeet.y, vFeet.z, sSummary.c_str());
		return kOk;
	}

	// The AI, then the lines from its eye to the feet (index 0) and to each point.
	const Reply* pAI = h.nAIRequest ? GetReply(h.nAIRequest) : LTNULL;
	if (!h.nAIRequest && !h.nLineRequest && fNow - h.fPoll >= kHidePoll)
	{
		h.nAIRequest = SendRequest("obj " + h.sAI);
		h.fPoll = fNow;
	}
	else if (pAI && pAI->bDone)
	{
		h.nAIRequest = 0;
		const std::string& s = pAI->sText;
		LTVector vAIPos, vAIDims;
		if (s.find("\"exists\":true") == std::string::npos || !HideJsonVector(s, "pos", vAIPos) || !HideJsonVector(s, "dims", vAIDims))
		{
			ReleaseAll();
			if (bPeek)
			{
				sResult = "no AI named " + h.sAI;
				return kFail;
			}
			sResult = CoverFormat("%s is gone, %s", h.sAI.c_str(), sSummary.c_str());
			return kOk;
		}
		h.vAI = vAIPos;
		const bool bUnder = s.find("\"hittable\":false") != std::string::npos;
		h.bUnder = bUnder;
		h.vEye = LTVector(vAIPos.x, (bUnder && h.bEye) ? h.fEye : vAIPos.y + 0.7f * vAIDims.y, vAIPos.z);
		h.aLinePoints.clear();
		h.aLinePoints.push_back(vFeet);
		for (size_t i = 0; i < h.aPoints.size(); ++i) h.aLinePoints.push_back(h.aPoints[i]);
		std::string sReq = "fireline";
		for (size_t i = 0; i < h.aLinePoints.size(); ++i)
		{
			const LTVector& p = h.aLinePoints[i];
			if (bPeek)
			{
				const LTVector vAim = bUnder ? h.vEye : vAIPos;
				sReq += CoverFormat(" %.0f %.0f %.0f %.0f %.0f %.0f", p.x, p.y + kPeekEye, p.z, vAim.x, vAim.y, vAim.z);
				continue;
			}
			LTVector vSide = p - h.vEye;
			vSide = LTVector(-vSide.z, 0.0f, vSide.x);
			if (vSide.MagSqr() > 1.0f) vSide.Normalize();
			const LTVector aBody[kHideLines] = { LTVector(p.x, p.y + 100.0f, p.z), LTVector(p.x, p.y + 54.0f, p.z),
				LTVector(p.x, p.y + 54.0f, p.z) + vSide * 20.0f, LTVector(p.x, p.y + 54.0f, p.z) - vSide * 20.0f };
			for (int k = 0; k < kHideLines; ++k)
				sReq += CoverFormat(" %.0f %.0f %.0f %.0f %.0f %.0f", h.vEye.x, h.vEye.y, h.vEye.z, aBody[k].x, aBody[k].y, aBody[k].z);
		}
		h.nLineRequest = SendRequest(sReq);
	}
	const Reply* pLines = h.nLineRequest ? GetReply(h.nLineRequest) : LTNULL;
	if (pLines && pLines->bDone)
	{
		h.nLineRequest = 0;
		std::vector<bool> aHidden;
		const std::string& s = pLines->sText;
		size_t nAt = 0;
		for (size_t i = 0; i < h.aLinePoints.size(); ++i)
		{
			bool bHidden = true;
			for (int k = 0; k < (bPeek ? 1 : kHideLines); ++k)
			{
				size_t nEnd = s.find('\n', nAt);
				std::string sLine = s.substr(nAt, nEnd == std::string::npos ? std::string::npos : nEnd - nAt);
				nAt = nEnd == std::string::npos ? s.size() : nEnd + 1;
				if (sLine.compare(0, 4, "wall") != 0) bHidden = false;
			}
			aHidden.push_back(bHidden);
		}
		// At a point, the verdict of the point holds: the line at the feet can differ by a few units.
		bool bHereHidden = !aHidden.empty() && aHidden[0];
		bool bAtPoint = false;
		for (size_t i = 1; i < aHidden.size(); ++i)
		{
			if (HideFlat(h.aLinePoints[i], vFeet) < kHideAt)
			{
				// A peek line that grazes a block can be clear from the point and cut from the feet, as the line of
				// "fire at" was (run g5: "wall 221 CoverBlock01.block"). Both must be clear.
				if (bPeek && aHidden[0]) aHidden[i] = true;
				bHereHidden = aHidden[i];
				bAtPoint = true;
				break;
			}
		}
		// peek ends only at one of its points: a fight can leave the player far from them, near the AI.
		const bool bHereFar = HideFlat(vFeet, h.vAI) >= h.fKeep && (bAtPoint || !bPeek);
		if (!bPeek && h.fLastLines > 0.0f && !bHereHidden) h.fSeenTime += fNow - h.fLastLines;
		h.fLastLines = fNow;
		// The goal: the nearest point of the wanted kind (hidden for hide, in the line of sight for peek), far enough from the AI.
		int nBest = -1;
		float fBest = 1.0e9f;
		for (size_t i = 1; i < aHidden.size(); ++i)
		{
			if (aHidden[i] != !bPeek || HideFlat(h.aLinePoints[i], h.vAI) < h.fKeep) continue;
			float fGap = HideFlat(h.aLinePoints[i], vFeet);
			if (fGap < fBest) { fBest = fGap; nBest = (int)i - 1; }
		}
		const float fNear = HideFlat(vFeet, h.vAI);
		if (fNear < h.fKeep && nBest < 0)
		{
			// The head aura of the Seeker kills also under the ground (probe g2). With no point to go to, the player
			// steps straight away from the AI (run g8: the Seeker came up 480 from a player that stayed, death).
			LTVector vAway = vFeet - h.vAI;
			vAway.y = 0.0f;
			if (vAway.MagSqr() < 1.0f) vAway = LTVector(1.0f, 0.0f, 0.0f);
			vAway.Normalize();
			LTVector vFlee = h.vAI + vAway * (h.fKeep + kFleeMargin);
			vFlee.y = vFeet.y;
			if (!h.bFleeing)
			{
				Log(cmd.sId, "info", CoverFormat("%s: %.0f from %s at (%.0f %.0f %.0f), nearer than keep %.0f, no point: steps away to (%.0f %.0f %.0f)",
					cmd.sVerb.c_str(), fNear, h.sAI.c_str(), h.vAI.x, h.vAI.y, h.vAI.z, h.fKeep, vFlee.x, vFlee.y, vFlee.z));
				h.bFleeing = true;
				h.nMoves++;
			}
			h.nTarget = -1;
			h.vFlee = vFlee;
		}
		else if (h.bFleeing)
		{
			h.bFleeing = false;
			cmd.move.eState = Mover::kIdle;
		}
		if (h.bFleeing) h.nNoPoint = 0;
		else if (bPeek && h.bUnder)
		{
			// No line reaches an AI under the ground: peek waits until it comes up.
			if (!h.bLoggedUnder) Log(cmd.sId, "info", CoverFormat("peek: %s cannot take damage now, the player waits", h.sAI.c_str()));
			h.bLoggedUnder = true;
			h.nTarget = -1;
			cmd.move.eState = Mover::kIdle;
			ReleaseAll();
		}
		else if (bHereHidden == !bPeek && bHereFar)
		{
			if (h.nTarget >= 0 || cmd.move.eState != Mover::kIdle) cmd.move.eState = Mover::kIdle;
			h.nTarget = -1;
			ReleaseAll();
			if (bPeek)
			{
				sResult = CoverFormat("at (%.0f %.0f %.0f), in the line of sight of %s at (%.0f %.0f %.0f), %d moves", vFeet.x, vFeet.y, vFeet.z, h.sAI.c_str(), h.vAI.x, h.vAI.y, h.vAI.z, h.nMoves);
				return kOk;
			}
			if (!h.bLoggedHidden)
			{
				Log(cmd.sId, "info", CoverFormat("hidden from %s at (%.0f %.0f %.0f), the AI at (%.0f %.0f %.0f)", h.sAI.c_str(), vFeet.x, vFeet.y, vFeet.z, h.vAI.x, h.vAI.y, h.vAI.z));
				h.bLoggedHidden = true;
			}
		}
		else if (nBest >= 0)
		{
			if (nBest != h.nTarget)
			{
				h.nTarget = nBest;
				h.nMoves++;
				h.bLoggedHidden = false;
				const LTVector& g = h.aPoints[nBest];
				Log(cmd.sId, "info", CoverFormat("%s: goes to (%.0f %.0f %.0f), %.0f away; %s at (%.0f %.0f %.0f), eye %.0f", bPeek ? "peek" : "hide", g.x, g.y, g.z, fBest, h.sAI.c_str(), h.vAI.x, h.vAI.y, h.vAI.z, h.vEye.y));
				cmd.move.eState = Mover::kIdle;
			}
		}
		else
		{
			if (bPeek && ++h.nNoPoint >= kPeekTries)
			{
				ReleaseAll();
				sResult = CoverFormat("no point in the line of sight of %s at (%.0f %.0f %.0f)", h.sAI.c_str(), h.vAI.x, h.vAI.y, h.vAI.z);
				return kFail;
			}
			if (!h.bLoggedNone)
			{
				Log(cmd.sId, "info", CoverFormat("no %s point from %s at (%.0f %.0f %.0f): the player stays", bPeek ? "peek" : "hidden", h.sAI.c_str(), h.vAI.x, h.vAI.y, h.vAI.z));
				h.bLoggedNone = true;
			}
			h.nTarget = -1;
			cmd.move.eState = Mover::kIdle;
			ReleaseAll();
		}
	}
	if (h.nTarget >= 0)
	{
		const LTVector& g = h.aPoints[h.nTarget];
		if (cmd.move.eState == Mover::kIdle || cmd.move.vGoal.Dist(g) > 1.0f) StartMove(cmd.move, g, kHideAt * 0.5f, Mover::kStraight, false, true);
		Mover::State eMove = UpdateMove(cmd.move);
		if (eMove == Mover::kFailed)
		{
			if (cmd.move.eMode == Mover::kStraight)
			{
				Log(cmd.sId, "info", CoverFormat("%s: the straight walk to (%.0f %.0f %.0f) failed, plan on the AI volumes", cmd.sVerb.c_str(), g.x, g.y, g.z));
				StartMove(cmd.move, g, kHideAt * 0.5f, Mover::kVolumes, false, true);
			}
			else
			{
				Log(cmd.sId, "info", CoverFormat("%s: no walk to (%.0f %.0f %.0f): the point is left out", cmd.sVerb.c_str(), g.x, g.y, g.z));
				h.aPoints.erase(h.aPoints.begin() + h.nTarget);
				h.nTarget = -1;
				cmd.move.eState = Mover::kIdle;
				if (h.aPoints.empty())
				{
					ReleaseAll();
					sResult = "no walk to any point, " + sSummary;
					return kFail;
				}
			}
		}
		else if (eMove == Mover::kArrived)
		{
			h.nTarget = -1;
			cmd.move.eState = Mover::kIdle;
		}
	}
	else if (h.bFleeing)
	{
		if (cmd.move.eState == Mover::kIdle || cmd.move.vGoal.Dist(h.vFlee) > kFleeMargin) StartMove(cmd.move, h.vFlee, kHideAt * 0.5f, Mover::kStraight, false, true);
		if (UpdateMove(cmd.move) == Mover::kFailed && cmd.move.eMode == Mover::kStraight) StartMove(cmd.move, h.vFlee, kHideAt * 0.5f, Mover::kVolumes, false, true);
	}
	sResult = (bPeek ? "peeks, " : "hides, ") + sSummary;
	return kRunning;
}
