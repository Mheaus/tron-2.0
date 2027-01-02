// ----------------------------------------------------------------------- //
//
// MODULE  : ConsoleVarRampMgr.cpp
//
// PURPOSE : The client part of the retail RAMPCONSOLEVAR and SINCONSOLEVAR
//           player commands (CSHELL.DLL 0x1009e240, 0x1009e3a0, 0x1009e510,
//           and the update at 0x1009e0a0).
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ConsoleVarRampMgr.h"
#include "MsgIDs.h"
#include "GameClientShell.h"
#include "VersionMgr.h"
#include <math.h>

namespace
{
	const float kTwoPi = 6.2831855f;
}

bool CConsoleVarRampMgr::GetVar(const char *pszVar, float &fValue) const
{
	HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar(pszVar);
	if (!hVar)
		return false;
	fValue = g_pLTClient->GetVarValueFloat(hVar);
	return true;
}

// The levels change the fog, the glow, the far plane and the view angle. The host of another machine gets no other variable.
static bool MayServerSet(const char* pszVar)
{
	bool bLocal = false;
	if (g_pLTClient->IsLocalToServer(&bLocal) == LT_OK && bLocal)
		return true;
	static const char* const s_aPrefixes[] = { "fog", "skyfog", "farz", "screenglow", "fov" };
	for (uint32 i = 0; i < ARRAY_LEN(s_aPrefixes); i++)
	{
		if (strnicmp(pszVar, s_aPrefixes[i], strlen(s_aPrefixes[i])) == 0 && !strpbrk(pszVar, " ;\"%()"))
			return true;
	}
	return false;
}

static void RunVarCommand(const char* pszVar, const char* pszValue)
{
	char szCmd[256];
	LTSNPrintF(szCmd, sizeof(szCmd), "%s \"%s\"", pszVar, pszValue);
	g_pLTClient->RunConsoleString(szCmd);
}

void CConsoleVarRampMgr::SetVar(const char *pszVar, float fValue)
{
	std::vector<Changed>::iterator it = m_Changed.begin();
	while (it != m_Changed.end() && stricmp(it->sVar.c_str(), pszVar) != 0)
		++it;
	if (it == m_Changed.end())
	{
		HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar(pszVar);
		const char* pszValue = hVar ? g_pLTClient->GetVarValueString(hVar) : LTNULL;
		if (pszValue)
			it = m_Changed.insert(m_Changed.end(), { pszVar, pszValue, fValue });
	}
	if (it != m_Changed.end())
		it->fLevelValue = fValue;

	char szCmd[128];
	LTSNPrintF(szCmd, sizeof(szCmd), "%s %4.2f", pszVar, fValue);
	g_pLTClient->RunConsoleString(szCmd);
}

void CConsoleVarRampMgr::HandleMsg(ILTMessage_Read *pMsg)
{
	uint8 nType = pMsg->Readuint8();
	char szVar[64];
	pMsg->ReadString(szVar, sizeof(szVar));
	if (!MayServerSet(szVar))
	{
		g_pLTClient->CPrint("The server may not change the console variable %s.", szVar);
		return;
	}

	Ramp ramp;
	ramp.sVar = szVar;
	ramp.bDone = false;
	ramp.fTime = 0.0f;
	ramp.fStart = ramp.fEnd = ramp.fCenter = ramp.fAmplitude = ramp.fRevertValue = 0.0f;

	if (nType == kConsoleVarRamp_Ramp)
	{
		bool bHasStart = (pMsg->Readuint8() != 0);
		float fStart = pMsg->Readfloat();
		ramp.fEnd = pMsg->Readfloat();
		ramp.fPeriod = pMsg->Readfloat();
		ramp.bSin = false;

		float fValue = 0.0f;
		if (!GetVar(szVar, fValue))
		{
			g_pLTClient->CPrint("RAMPCONSOLEVAR: no console variable %s. Nothing changes.", szVar);
			Stop(szVar, false);
			return;
		}
		ramp.fStart = bHasStart ? fStart : fValue;
		Add(ramp);
		return;
	}

	float fMin = pMsg->Readfloat();
	float fMax = pMsg->Readfloat();
	float fPeriod = pMsg->Readfloat();

	if (nType == kConsoleVarRamp_Stop || nType == kConsoleVarRamp_Revert)
	{
		Stop(szVar, nType == kConsoleVarRamp_Revert);
		return;
	}
	if (nType != kConsoleVarRamp_Sin)
	{
		g_pLTClient->CPrint("MID_CONSOLEVAR_RAMP: unknown type %u for %s.", nType, szVar);
		return;
	}

	if (fPeriod <= 0.0f)
	{
		g_pLTClient->CPrint("SINCONSOLEVAR %s: period %.2f. Nothing changes.", szVar, fPeriod);
		return;
	}

	float fValue = 0.0f;
	if (!GetVar(szVar, fValue))
	{
		g_pLTClient->CPrint("SINCONSOLEVAR: no console variable %s. Nothing changes.", szVar);
		Stop(szVar, false);
		return;
	}
	ramp.bSin = true;
	ramp.fPeriod = fPeriod;
	// Retail computes the center as min + max / 2, not as the middle of min and max.
	// The levels are made for this curve, so keep it.
	ramp.fCenter = fMin + fMax * 0.5f;
	ramp.fAmplitude = (fMax - fMin) * 0.5f;
	ramp.fRevertValue = fValue;
	Add(ramp);
}

void CConsoleVarRampMgr::Add(const Ramp &ramp)
{
	Stop(ramp.sVar.c_str(), false);
	m_Ramps.push_back(ramp);
}

void CConsoleVarRampMgr::Stop(const char *pszVar, bool bRevert)
{
	for (std::vector<Ramp>::iterator it = m_Ramps.begin(); it != m_Ramps.end(); ++it)
	{
		if (stricmp(it->sVar.c_str(), pszVar) != 0)
			continue;
		if (bRevert)
			SetVar(pszVar, it->fRevertValue);
		m_Ramps.erase(it);
		return;
	}
}

void CConsoleVarRampMgr::Update()
{
	if (m_Ramps.empty() || g_pGameClientShell->IsGamePaused())
		return;

	float fFrameTime = g_pGameClientShell->GetFrameTime();
	for (std::vector<Ramp>::iterator it = m_Ramps.begin(); it != m_Ramps.end(); ++it)
	{
		Ramp &ramp = *it;
		ramp.fTime += fFrameTime;
		if (ramp.fTime >= ramp.fPeriod)
		{
			if (ramp.bSin)
				ramp.fTime = fmodf(ramp.fTime, ramp.fPeriod);
			else
				ramp.bDone = true;
		}

		float fValue;
		if (ramp.bSin)
			fValue = ramp.fCenter + ramp.fAmplitude * sinf(kTwoPi * ramp.fTime / ramp.fPeriod);
		else if (ramp.bDone)
			fValue = ramp.fEnd;
		else
			fValue = ramp.fStart + (ramp.fEnd - ramp.fStart) * (ramp.fTime / ramp.fPeriod);

		if (g_pLTClient->GetConsoleVar(ramp.sVar.c_str()))
			SetVar(ramp.sVar.c_str(), fValue);
	}

	for (std::vector<Ramp>::iterator it = m_Ramps.begin(); it != m_Ramps.end(); )
	{
		if (it->bDone)
			it = m_Ramps.erase(it);
		else
			++it;
	}
}

void CConsoleVarRampMgr::WriteConfigFile()
{
	for (size_t i = 0; i < m_Changed.size(); i++)
		RunVarCommand(m_Changed[i].sVar.c_str(), m_Changed[i].sPlayerValue.c_str());
	g_pLTClient->WriteConfigFile("autoexec.cfg");
	const std::vector<Changed> lstChanged = m_Changed;
	for (size_t i = 0; i < lstChanged.size(); i++)
		SetVar(lstChanged[i].sVar.c_str(), lstChanged[i].fLevelValue);
}

void CConsoleVarRampMgr::GiveBackPlayerValues()
{
	m_Ramps.clear();
	for (size_t i = 0; i < m_Changed.size(); i++)
		RunVarCommand(m_Changed[i].sVar.c_str(), m_Changed[i].sPlayerValue.c_str());
	m_Changed.clear();
}

void CConsoleVarRampMgr::Save(ILTMessage_Write *pMsg, SaveDataState eSaveDataState)
{
	// As retail, only a saved game keeps the ramps. A level change drops them.
	bool bKeep = (eSaveDataState == eSaveDataSaveGameSlot || eSaveDataState == eSaveDataQuickSave ||
		eSaveDataState == eSaveDataAutoSave);
	if (!bKeep)
	{
		pMsg->Writeuint32(0);
		pMsg->Writeuint32(0);
		return;
	}

	pMsg->Writeuint32((uint32)m_Ramps.size());
	for (std::vector<Ramp>::const_iterator it = m_Ramps.begin(); it != m_Ramps.end(); ++it)
	{
		pMsg->WriteString(it->sVar.c_str());
		pMsg->Writebool(it->bSin);
		pMsg->Writefloat(it->fPeriod);
		pMsg->Writefloat(it->fTime);
		pMsg->Writefloat(it->fStart);
		pMsg->Writefloat(it->fEnd);
		pMsg->Writefloat(it->fCenter);
		pMsg->Writefloat(it->fAmplitude);
		pMsg->Writefloat(it->fRevertValue);
	}

	pMsg->Writeuint32((uint32)m_Changed.size());
	for (size_t i = 0; i < m_Changed.size(); i++)
	{
		pMsg->WriteString(m_Changed[i].sVar.c_str());
		pMsg->Writefloat(m_Changed[i].fLevelValue);
	}
}

void CConsoleVarRampMgr::Load(ILTMessage_Read *pMsg)
{
	m_Ramps.clear();
	uint32 nRamps = pMsg->Readuint32();
	for (uint32 i = 0; i < nRamps && !pMsg->EOM(); ++i)
	{
		char szVar[64];
		pMsg->ReadString(szVar, sizeof(szVar));
		Ramp ramp;
		ramp.sVar = szVar;
		ramp.bDone = false;
		ramp.bSin = pMsg->Readbool();
		ramp.fPeriod = pMsg->Readfloat();
		ramp.fTime = pMsg->Readfloat();
		ramp.fStart = pMsg->Readfloat();
		ramp.fEnd = pMsg->Readfloat();
		ramp.fCenter = pMsg->Readfloat();
		ramp.fAmplitude = pMsg->Readfloat();
		ramp.fRevertValue = pMsg->Readfloat();
		if (MayServerSet(szVar))
			m_Ramps.push_back(ramp);
	}

	if (g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronLevelConsoleVars)
		return;
	const uint32 nChanged = pMsg->Readuint32();
	for (uint32 i = 0; i < nChanged && !pMsg->EOM(); ++i)
	{
		char szVar[64];
		pMsg->ReadString(szVar, sizeof(szVar));
		const float fValue = pMsg->Readfloat();
		if (MayServerSet(szVar) && g_pLTClient->GetConsoleVar(szVar))
			SetVar(szVar, fValue);
	}
}
