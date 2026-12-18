#include "Stdafx.h"
#include "TestBot.h"
#include "RunRecorder.h"
#include "CMoveMgr.h"
#include "ClientWeapon.h"
#include "ClientWeaponMgr.h"
#include "CommandIDs.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include "TestBotSubs.h"
#include "WeaponMgr.h"
#include <math.h>
#include <string>

// The client half of the run recorder (game/shared/RunRecorder.h): the player, the commands that the bot holds, the
// subroutines, the bot lines, the paths and the decisions. Each function returns at once if the recorder is off.
namespace
{
	using RunRecorder::Format;
	using RunRecorder::Quote;

	struct Last
	{
		bool		bValid;
		int			x, y, z, nYaw, nPitch, nHealth, nEnergy;
		bool		bGround, bDead;
		std::string	sWeapon, sHeld, sSubs;
		float		fNextSample, fNextSubs;
		std::string	sSeen;
		Last() : bValid(false), x(0), y(0), z(0), nYaw(0), nPitch(0), nHealth(0), nEnergy(0), bGround(false), bDead(false), fNextSample(0.0f), fNextSubs(0.0f) {}
	};

	Last& L()
	{
		static Last s_Last;
		return s_Last;
	}

	float SampleStep()
	{
		static const float s_fStep = getenv("LT_RECORD_HZ") && atoi(getenv("LT_RECORD_HZ")) > 0 ? 1.0f / (float)atoi(getenv("LT_RECORD_HZ")) : 0.1f;
		return s_fStep;
	}

	const char* CommandName(int nCommand)
	{
		switch (nCommand)
		{
			case COMMAND_ID_FORWARD:		return "fwd";
			case COMMAND_ID_REVERSE:		return "back";
			case COMMAND_ID_ACTIVATE:		return "use";
			case COMMAND_ID_DUCK:			return "duck";
			case COMMAND_ID_JUMP:			return "jump";
			case COMMAND_ID_RUN:			return "run";
			case COMMAND_ID_FIRING:			return "fire";
			case COMMAND_ID_ALT_FIRING:		return "alt";
			case COMMAND_ID_STRAFE_LEFT:	return "sl";
			case COMMAND_ID_STRAFE_RIGHT:	return "sr";
			case COMMAND_ID_LEAN_LEFT:		return "ll";
			case COMMAND_ID_LEAN_RIGHT:		return "lr";
			case COMMAND_ID_DEFEND:			return "block";
			default:						return LTNULL;
		}
	}

	std::string CurrentWeaponName()
	{
		CClientWeaponMgr* pMgr = g_pPlayerMgr->GetClientWeaponMgr();
		const CClientWeapon* pWeapon = pMgr ? dynamic_cast<const CClientWeapon*>(pMgr->GetCurrentClientWeapon()) : LTNULL;
		const WEAPON* pData = pWeapon ? g_pWeaponMgr->GetWeapon(pWeapon->GetWeaponId()) : LTNULL;
		return pData && pData->szName ? pData->szName : "";
	}

	int Round(float f) { return (int)floorf(f + 0.5f); }
}

void CTestBot::RecordFrame()
{
	if (!RunRecorder::On()) return;
	Last& l = L();
	std::string sHeld;
	for (int i = 0; i < kMaxCommands; ++i)
	{
		if (!m_abHeld[i]) continue;
		const char* szName = CommandName(i);
		sHeld += sHeld.empty() ? "" : ",";
		sHeld += szName ? Quote(szName) : Format("\"c%d\"", i);
	}
	if (sHeld != l.sHeld)
	{
		l.sHeld = sHeld;
		RunRecorder::Line(Format("{\"k\":\"in\",\"t\":%u,\"c\":[", RunRecorder::Ms()) + sHeld + "]}");
	}
	float fNow = Now();
	if (fNow < l.fNextSample && fNow > l.fNextSample - 2.0f * SampleStep()) return;
	l.fNextSample = fNow + SampleStep();
	LTVector vPos, vDims;
	if (!IsPlaying() || !g_pPlayerMgr->IsPlayerInWorld() || !GetPlayerPos(vPos, vDims))
	{
		l.bValid = false;
		return;
	}
	bool bAll = !l.bValid;
	l.bValid = true;
	std::string s;
	int x = Round(vPos.x), y = Round(vPos.y - vDims.y), z = Round(vPos.z);
	if (bAll || abs(x - l.x) >= 2 || abs(y - l.y) >= 2 || abs(z - l.z) >= 2)
	{
		l.x = x; l.y = y; l.z = z;
		s += Format(",\"p\":[%d,%d,%d]", x, y, z);
	}
	int nYaw = Round(g_pPlayerMgr->GetYaw() * 180.0f / MATH_PI);
	nYaw = ((nYaw % 360) + 360) % 360;
	int nPitch = Round(-g_pPlayerMgr->GetPitch() * 180.0f / MATH_PI);
	int nStep = abs(nYaw - l.nYaw);
	if (nStep > 180) nStep = 360 - nStep;
	if (bAll || nStep >= 5 || abs(nPitch - l.nPitch) >= 5)
	{
		l.nYaw = nYaw; l.nPitch = nPitch;
		s += Format(",\"y\":%d,\"pi\":%d", nYaw, nPitch);
	}
	int nHealth = (int)g_pPlayerStats->GetHealth(), nEnergy = (int)g_pPlayerStats->GetEnergy();
	if (bAll || nHealth != l.nHealth) { l.nHealth = nHealth; s += Format(",\"hp\":%d,\"mhp\":%u", nHealth, g_pPlayerStats->GetMaxHealth()); }
	if (bAll || nEnergy != l.nEnergy) { l.nEnergy = nEnergy; s += Format(",\"en\":%d,\"men\":%u", nEnergy, g_pPlayerStats->GetMaxEnergy()); }
	std::string sWeapon = CurrentWeaponName();
	if (bAll || sWeapon != l.sWeapon) { l.sWeapon = sWeapon; s += ",\"w\":" + Quote(sWeapon); }
	bool bGround = g_pPlayerMgr->GetMoveMgr()->IsOnGround(), bDead = g_pPlayerMgr->IsPlayerDead();
	if (bAll || bGround != l.bGround) { l.bGround = bGround; s += Format(",\"gnd\":%d", bGround ? 1 : 0); }
	if (bAll || bDead != l.bDead) { l.bDead = bDead; s += Format(",\"dead\":%d", bDead ? 1 : 0); }
	if (bAll) s += ",\"world\":" + Quote(m_sWorld);
	if (!s.empty()) RunRecorder::Line(Format("{\"k\":\"pl\",\"t\":%u,\"gt\":%.2f", RunRecorder::Ms(), fNow) + s + "}");

	if (!bAll && fNow < l.fNextSubs && fNow > l.fNextSubs - 2.0f) return;
	l.fNextSubs = fNow + 1.0f;
	std::string sSubs;
	const PlayerSubroutineArray& aSubs = g_pSubroutineMgr->GetPlayerSubroutines();
	for (size_t i = 0; i < aSubs.size(); ++i)
	{
		if (!aSubs[i] || !aSubs[i]->pTronSubroutine || !TestBotSubs::InMemory(aSubs[i])) continue;
		sSubs += (sSubs.empty() ? "" : ",") + Quote(TestBotSubs::Describe(aSubs[i]));
	}
	if (sSubs != l.sSubs)
	{
		l.sSubs = sSubs;
		RunRecorder::Line(Format("{\"k\":\"subs\",\"t\":%u,\"s\":[", RunRecorder::Ms()) + sSubs + "]}");
	}
}

void CTestBot::RecordLog(const std::string& sId, const char* szStatus, const std::string& sText)
{
	if (!RunRecorder::On()) return;
	RunRecorder::Line(Format("{\"k\":\"bot\",\"t\":%u,\"gt\":%.2f,\"id\":%s,\"ph\":\"%s\",\"x\":", RunRecorder::Ms(), Now(), Quote(sId).c_str(), szStatus)
		+ Quote(sText) + "}");
	// A load and a world change empty the server table: the next sample writes all the fields of the player.
	if (strcmp(szStatus, "start") == 0 && (sText.compare(0, 5, "load ") == 0 || sText.compare(0, 9, "quickload") == 0)) L().bValid = false;
}

void CTestBot::RecordPath(const Mover& move)
{
	if (!RunRecorder::On()) return;
	static const char* const s_aModes[] = { "volumes", "grid", "straight" };
	std::string sPoints, sExclude;
	for (size_t i = 0; i < move.aPoints.size(); ++i)
	{
		const TestBotNav::PathPoint& p = move.aPoints[i];
		sPoints += Format("%s[%d,%d,%d,\"%c%s\"", i ? "," : "", Round(p.vPos.x), Round(p.vPos.y), Round(p.vPos.z), p.cKind ? p.cKind : 'm', p.bJump ? "j" : "");
		sPoints += p.sLink.empty() ? "]" : "," + Quote(p.sLink) + "]";
	}
	for (size_t i = 0; i < move.aExclude.size(); ++i) sExclude += (i ? "," : "") + Quote(move.aExclude[i]);
	RunRecorder::Line(Format("{\"k\":\"path\",\"t\":%u,\"gt\":%.2f,\"id\":%s,\"mode\":\"%s\",\"from\":[%d,%d,%d],\"goal\":[%d,%d,%d],\"r\":%d,\"pts\":[",
		RunRecorder::Ms(), Now(), Quote(m_bCurrent ? m_Current.sId : "-").c_str(), s_aModes[move.eMode < 3 ? move.eMode : 0],
		Round(move.vFrom.x), Round(move.vFrom.y), Round(move.vFrom.z), Round(move.vGoal.x), Round(move.vGoal.y), Round(move.vGoal.z), Round(move.fRadius))
		+ sPoints + "],\"excl\":[" + sExclude + "],\"note\":" + Quote(move.sNote) + "}");
}

void CTestBot::RecordDecision(const std::string& sId, const char* szKind, const std::string& sFields)
{
	if (!RunRecorder::On()) return;
	RunRecorder::Line(Format("{\"k\":\"dec\",\"t\":%u,\"gt\":%.2f,\"id\":%s,\"d\":\"%s\"", RunRecorder::Ms(), Now(), Quote(sId).c_str(), szKind) + sFields + "}");
}

void CTestBot::RecordSeen()
{
	if (!RunRecorder::On()) return;
	std::string s;
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		// Distances in steps of 50, so that a walk does not write a line in each answer.
		s += Format("%s[%s,%d,%d,%d,%d,%d]", i ? "," : "", Quote(e.sName).c_str(), (int)(e.fDist / 50.0f) * 50, e.bLos ? 1 : 0, e.bTargetsPlayer ? 1 : 0,
			e.bCanShoot ? 1 : 0, (int)e.fHealth);
	}
	if (s == L().sSeen) return;
	L().sSeen = s;
	RunRecorder::Line(Format("{\"k\":\"see\",\"t\":%u,\"gt\":%.2f,\"id\":%s,\"e\":[", RunRecorder::Ms(), Now(), Quote(m_bCurrent ? m_Current.sId : "-").c_str()) + s + "]}");
}
