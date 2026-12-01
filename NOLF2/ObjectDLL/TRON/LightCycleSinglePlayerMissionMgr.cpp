#include "StdAfx.h"
#include "LightCycleSinglePlayerMissionMgr.h"
#include "GameServerShell.h"
#include "CircuitButeMgr.h"
#include "LightCycleButeMgr.h"
#include "LightCycleShared.h"
#include "LightCycleGameOptions.h"
#include "MsgIDs.h"

namespace
{
	const LightCycleGameOptions& GetOptions()
	{
		return g_pGameServerShell->GetServerGameOptions().m_LightCycle;
	}
}

CLightCycleSinglePlayerMissionMgr::CLightCycleSinglePlayerMissionMgr()
{
	m_nMode = kLCGameMode_None;
	m_nWave = 0;
	m_nWaveCount = 0;
}

CLightCycleSinglePlayerMissionMgr* CLightCycleSinglePlayerMissionMgr::Get()
{
	return dynamic_cast<CLightCycleSinglePlayerMissionMgr*>(g_pServerMissionMgr);
}

bool CLightCycleSinglePlayerMissionMgr::StartGame( ILTMessage_Read& msg )
{
	if( !CSinglePlayerMissionMgr::StartGame( msg ))
		return false;

	const LightCycleGameOptions& options = GetOptions();
	m_nMode = options.nMode;
	m_nWaveCount = 0;
	if (m_nMode == kLCGameMode_Circuit)
	{
		const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(options.nCircuit);
		if (!pCircuit)
		{
			g_pLTServer->CPrint("LightCycleGame: circuit %d does not exist. The waves have the default settings.", options.nCircuit);
		}
		else
		{
			m_nWaveCount = (uint8)pCircuit->Waves.size();
		}
	}
	SetWave(0);
	return true;
}

void CLightCycleSinglePlayerMissionMgr::LevelStarted()
{
	CSinglePlayerMissionMgr::LevelStarted();
	SendGameSettings();
}

void CLightCycleSinglePlayerMissionMgr::SetWave(uint8 nWave)
{
	m_nWave = nWave;

	const LightCycleGameOptions& options = GetOptions();
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	int nSpeedId = options.nGameSpeed;
	int nTrailId = options.nTrailLength;
	if (m_nMode == kLCGameMode_Circuit)
	{
		const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(options.nCircuit);
		if (pCircuit && nWave < pCircuit->Waves.size())
		{
			nSpeedId = pCircuit->Waves[nWave].nSpeedScalarId;
			nTrailId = pCircuit->Waves[nWave].nTrailLengthId;
		}
	}
	pButes->SetGameSettings(pButes->GetGameSpeedScalar(nSpeedId), pButes->GetTrailLengthValue(nTrailId));
	g_pLTServer->CPrint("LightCycleGame: wave %d of %d, speed %d (x%.2f), trail %d (%.0f)", (int)nWave + 1, (int)m_nWaveCount,
		nSpeedId, pButes->GetSpeedScalar(), nTrailId, pButes->GetTrailLengthValue(nTrailId));
}

void CLightCycleSinglePlayerMissionMgr::SendGameSettings()
{
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_GAME_SETTINGS);
	cMsg.Writefloat(pButes->GetSpeedScalar());
	cMsg.Writefloat(pButes->GetMaxTrailLength(NULL));
	cMsg.Writeuint8(m_nWave);
	cMsg.Writeuint8(m_nWaveCount);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

void CLightCycleSinglePlayerMissionMgr::OnWaveComplete()
{
	// Retail: WAVECOMPLETE counts in circuit play only. After the last wave, the wave goes back to the first.
	if (m_nMode != kLCGameMode_Circuit) return;

	uint8 nNext = (uint8)(m_nWave + 1);
	if (nNext >= m_nWaveCount)
	{
		// The circuit ends after its last wave. The client keeps the last wave, so it does not show the intro of wave 1.
		SetWave(0);
		return;
	}
	SetWave(nNext);
	SendGameSettings();
}

void CLightCycleSinglePlayerMissionMgr::OnSpawnAICycles()
{
	// Retail: SPAWNAICYCLES spawns the opponents of custom play only.
	if (m_nMode != kLCGameMode_Custom) return;
	g_pLTServer->CPrint("LightCycleGame: SPAWNAICYCLES of custom play is not ported. No opponent comes.");
}

void FilterStartPointsByGameType(GameStartPoint::StartPointList& lstStartPts, uint8 nLightCycleMode)
{
	const char* szWanted = GetLightCycleStartPointType(nLightCycleMode);
	GameStartPoint::StartPointList lstMatch;
	bool bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;
	for (uint32 i = 0; i < lstStartPts.size(); i++)
	{
		const std::string& sType = lstStartPts[i]->GetGameType();
		if (bDebug) g_pLTServer->CPrint("LTCYCLE start point %s type \"%s\" wanted %s", GetObjectName(lstStartPts[i]->m_hObject), sType.c_str(), szWanted);
		if (sType.empty() || !stricmp(sType.c_str(), szWanted))
		{
			lstMatch.push_back(lstStartPts[i]);
		}
	}

	if (lstMatch.empty())
	{
		g_pLTServer->CPrint("FindStartPoint: no start point has the game type %s. All %d start points stay valid.",
			szWanted, (int)lstStartPts.size());
		return;
	}
	lstStartPts.swap(lstMatch);
}
