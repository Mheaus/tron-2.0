#include "StdAfx.h"
#include "LightCycleSpeed.h"
#include "LightCycleShared.h"

LightCycleZone GetLightCycleZone(ILTCSBase* pBase, const LTVector& vPoint)
{
	HOBJECT aContainers[8];
	uint32 nContainers = pBase->GetPointContainers(&vPoint, aContainers, 8);
	nContainers = LTMIN(nContainers, (uint32)8);
	for (uint32 i = 0; i < nContainers; i++)
	{
		// A volume that is hidden by its property is still a container.
		uint32 dwUserFlags = 0;
		pBase->Common()->GetObjectFlags(aContainers[i], OFT_User, dwUserFlags);
		if (!(dwUserFlags & USRFLG_VISIBLE)) continue;

		uint16 nCode = 0;
		if (!pBase->GetContainerCode(aContainers[i], &nCode)) continue;
		if (nCode == (uint16)CC_LIGHTCYCLE_SPEEDZONE) return kLightCycleZone_Speed;
		if (nCode == (uint16)CC_LIGHTCYCLE_SLOWZONE) return kLightCycleZone_Slow;
	}
	return kLightCycleZone_None;
}

CLightCycleSpeed::CLightCycleSpeed()
{
	memset(&m_Values, 0, sizeof(m_Values));
	m_fTurboLeft = m_fCurseLeft = m_fSpeed = 0.0f;
	m_eZone = kLightCycleZone_None;
	m_bAccel = false;
}

void CLightCycleSpeed::Init(const LIGHTCYCLE_SPEEDS& speeds)
{
	m_Values = speeds;
	m_fTurboLeft = m_fCurseLeft = 0.0f;
	m_eZone = kLightCycleZone_None;
	m_bAccel = false;
	m_fSpeed = m_Values.fBaseSpeed;
}

float CLightCycleSpeed::WallRate(int nGap, float fMaxWallDist)
{
	const int nMax = (int)fMaxWallDist;
	if (nGap < 0 || nGap >= nMax) return 0.0f;
	if (nMax <= 1) return 1.0f;
	return 1.0f - (float)(nGap - 1) / (float)(nMax - 1);
}

// Retail OBJECT.LTO 0x100b393b..0x100b3bd7: one rate and one pair of limits act on the speed in each step.
float CLightCycleSpeed::Update(float fFrameTime, bool bAccel, bool bBrake, float fWallRate, LightCycleZone eZone)
{
	const CLightCycleButeMgr* pButeMgr = CLightCycleButeMgr::Instance();
	const LIGHTCYCLE_GLOBALS& globals = pButeMgr->GetGlobals();
	m_eZone = eZone;
	m_bAccel = bAccel;

	const bool bCurse = m_fCurseLeft > 0.0f;
	const bool bTurbo = m_fTurboLeft > 0.0f;
	if (bCurse) m_fCurseLeft -= fFrameTime;
	if (bTurbo) m_fTurboLeft -= fFrameTime;

	const float fKeyRate = bAccel ? m_Values.fTurboAccelRate : (bBrake ? -m_Values.fBrakeDecelRate : 0.0f);
	const float fTrailRate = fWallRate * m_Values.fMaxWallAccelRate;
	float fRate, fMin = m_Values.fMinSpeed, fMax;
	if (eZone == kLightCycleZone_Speed)
	{
		fRate = globals.fSpeedZoneAccelRate;
		fMax = globals.fMaxSpeedZoneSpeed * pButeMgr->GetSpeedScalar();
	}
	else if (eZone == kLightCycleZone_Slow)
	{
		fRate = -globals.fSlowZoneDecelRate;
		fMin = globals.fMinSlowZoneSpeed * pButeMgr->GetSpeedScalar();
		fMax = globals.fMaxTurboCurseSpeed;
	}
	else if (bCurse)
	{
		fRate = globals.fTurboCurseAccelRate;
		fMax = globals.fMaxTurboCurseSpeed;
	}
	else if (bTurbo)
	{
		fRate = m_Values.fTurboAccelRate;
		fMax = m_Values.fMaxTurboSpeed;
	}
	else
	{
		fRate = fTrailRate + fKeyRate;
		fMax = m_Values.fBaseSpeed + (fKeyRate > 0.0f ? m_Values.fMaxManualSpeedAdd : 0.0f) + (fTrailRate > 0.0f ? m_Values.fMaxExternalSpeedAdd : 0.0f);
	}

	if (fRate == 0.0f)
	{
		if (m_fSpeed > m_Values.fBaseSpeed)
			m_fSpeed = LTMAX(m_Values.fBaseSpeed, m_fSpeed - m_Values.fNormalDecelRate * fFrameTime);
		else
			m_fSpeed = LTMIN(m_Values.fBaseSpeed, m_fSpeed + m_Values.fNormalAccelRate * fFrameTime);
		return m_fSpeed;
	}

	// A cycle is slower than the missile.
	if (fMax >= globals.fMissileSpeed)
		fMax = globals.fMissileSpeed - 50.0f;

	if (m_fSpeed > fMax)
		m_fSpeed -= (bBrake ? m_Values.fBrakeDecelRate : m_Values.fNormalDecelRate) * fFrameTime;
	else
		m_fSpeed = LTMIN(fMax, m_fSpeed + fRate * fFrameTime);
	m_fSpeed = LTMAX(fMin, m_fSpeed);
	return m_fSpeed;
}

void CLightCycleSpeed::OnTurn()
{
	if (m_fCurseLeft > 0.0f || m_eZone != kLightCycleZone_None) return;
	if (m_fSpeed > m_Values.fMinSpeed) m_fSpeed -= (m_fSpeed - m_Values.fMinSpeed) * m_Values.fTurnSpeedLossPercent;
}
