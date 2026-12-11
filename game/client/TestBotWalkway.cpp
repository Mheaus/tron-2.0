#include "Stdafx.h"
#include "TestBot.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

// tilewait <tile> targets <t1> <t2> [clear <d>] [cross <s>] [steady <s>]: waits until a floor tile that shots can drop
// is safe to cross. m05-02: the tank turrets fire at two keyframed targets that run along the walkway tiles in
// opposite directions (about 350 units/s). A tile hides 0.8 s after a hit and comes back 10.4 s later. The tile is
// safe when:
// - it is visible, and it did not flicker (a hidden reply) for <steady> s (default 1);
// - neither target comes nearer than <clear> (flat, default 400) to the tile in the next <cross> s (default 2), on a
//   straight line at its last velocity.
// The script then crosses with a straight goto.
// The turrets aim at the targets only after the player enters ltanktrigger. Before that, they aim at the player.
namespace
{
	std::string WalkwayFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool WalkwayParse(const std::string& s, bool& bVisible, LTVector& vPos)
	{
		if (s.find("\"exists\":true") == std::string::npos) return false;
		bVisible = s.find("\"visible\":true") != std::string::npos;
		size_t nPos = s.find("\"pos\":[");
		if (nPos == std::string::npos) return false;
		return sscanf(s.c_str() + nPos + 7, "%f,%f,%f", &vPos.x, &vPos.y, &vPos.z) == 3;
	}

	float WalkwayFlat(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

CTestBot::Status CTestBot::TileWaitCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	TileWait& w = m_TileWait;
	const float fNow = Now();
	if (cmd.nStage == 0)
	{
		if (a.size() < 4 || a[1] != "targets")
		{
			sResult = "tilewait <tile> targets <t1> <t2> [clear <d>] [cross <s>] [steady <s>]";
			return kFail;
		}
		w = TileWait();
		w.aNames[0] = a[0];
		w.aNames[1] = a[2];
		w.aNames[2] = a[3];
		for (size_t i = 4; i + 1 < a.size(); i += 2)
		{
			float f = (float)atof(a[i + 1].c_str());
			if (a[i] == "clear") w.fClear = f;
			else if (a[i] == "cross") w.fCross = f;
			else if (a[i] == "steady") w.fSteady = f;
		}
		cmd.nStage = 1;
		cmd.fValue = fNow;
	}
	for (int i = 0; i < 3; ++i)
	{
		const Reply* pReply = w.anRequest[i] ? GetReply(w.anRequest[i]) : LTNULL;
		if (w.anRequest[i] && (!pReply || !pReply->bDone)) continue;
		if (pReply)
		{
			bool bVisible = false;
			LTVector vPos;
			if (!WalkwayParse(pReply->sText, bVisible, vPos))
			{
				sResult = "no object named '" + w.aNames[i] + "'";
				return kFail;
			}
			if (i == 0)
			{
				w.vTile = vPos;
				if (!bVisible) w.fSteadySince = -1.0f;
				else if (w.fSteadySince < 0.0f) w.fSteadySince = fNow;
				w.bTileSeen = true;
			}
			else
			{
				int t = i - 1;
				float fDt = fNow - w.afSeen[t];
				if (w.afSeen[t] >= 0.0f && fDt > 0.05f) w.avVel[t] = (vPos - w.avPos[t]) / fDt;
				if (w.afSeen[t] < 0.0f || fDt > 0.05f)
				{
					w.avPos[t] = vPos;
					if (w.afSeen[t] >= 0.0f) w.abMoving[t] = true;
					w.afSeen[t] = fNow;
				}
			}
		}
		w.anRequest[i] = SendRequest("obj " + w.aNames[i]);
	}
	if (!w.bTileSeen || !w.abMoving[0] || !w.abMoving[1]) return kRunning;

	float afNearest[2];
	for (int t = 0; t < 2; ++t)
	{
		afNearest[t] = 1.0e9f;
		for (float s = 0.0f; s <= w.fCross + 0.001f; s += 0.1f)
			afNearest[t] = LTMIN(afNearest[t], WalkwayFlat(w.avPos[t] + w.avVel[t] * (fNow - w.afSeen[t] + s), w.vTile));
	}
	float fSteady = w.fSteadySince < 0.0f ? 0.0f : fNow - w.fSteadySince;
	std::string sState = WalkwayFormat("tile %s steady %.1f s; %s comes to %.0f, %s to %.0f in %.1f s", w.aNames[0].c_str(), fSteady,
		w.aNames[1].c_str(), afNearest[0], w.aNames[2].c_str(), afNearest[1], w.fCross);
	if (fSteady >= w.fSteady && afNearest[0] >= w.fClear && afNearest[1] >= w.fClear)
	{
		sResult = sState;
		return kOk;
	}
	if (fNow - cmd.fValue >= 2.0f)
	{
		cmd.fValue = fNow;
		Log(cmd.sId, "info", "wait: " + sState);
	}
	return kRunning;
}
