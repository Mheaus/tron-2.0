#include "StdAfx.h"
#include "HealthZone.h"
#include "Character.h"
#include "PlayerObj.h"

LINKFROM_MODULE( HealthZone );

// Retail props 0x10344b90: DamageType "UNSPECIFIED" (hidden) and TintColor (200, 0, 0) replace the VolumeBrush ones.
BEGIN_CLASS(HealthZone)
	ADD_STRINGPROP_FLAG(DamageType, "UNSPECIFIED", PF_STATICLIST | PF_HIDDEN)
	ADD_COLORPROP_FLAG(TintColor, 200.0f, 0.0f, 0.0f, 0)
END_CLASS_DEFAULT_FLAGS_PLUGIN(HealthZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL, CVolumePlugin)

CMDMGR_BEGIN_REGISTER_CLASS( HealthZone )
CMDMGR_END_REGISTER_CLASS( HealthZone, VolumeBrush )

// Retail 0x10020e00. The first part is the VolumeBrush physics without its damage. Then, for a character only:
// the hit points go down by Damage * frame time, clamped to 0 .. max. A god mode player keeps its hit points.
// No damage message, armor or effect, except at 0 hit points (below 1): a DT_EXPLODE kill of 100000.
void HealthZone::UpdatePhysics(ContainerPhysics* pCPStruct)
{
	if (m_bHidden || !pCPStruct || !pCPStruct->m_hObject)
		return;

	const LTFLOAT fDamagePerSecond = m_fDamage;
	m_fDamage = 0.0f;
	VolumeBrush::UpdatePhysics(pCPStruct);
	m_fDamage = fDamagePerSecond;

	if (!IsCharacter(pCPStruct->m_hObject) || fabsf(fDamagePerSecond) <= 1.1920929e-7f)
		return;

	const LTFLOAT fAmount = fDamagePerSecond * g_pLTServer->GetFrameTime();
	if (fAmount == 0.0f)
		return;

	CCharacter* pCharacter = dynamic_cast<CCharacter*>(g_pLTServer->HandleToObject(pCPStruct->m_hObject));
	if (!pCharacter)
		return;
	CDestructible* pDestructible = pCharacter->GetDestructible();

	LTFLOAT fHitPoints = pDestructible->GetHitPoints() - fAmount;
	bool bKill;
	if (fHitPoints < 0.0f)
	{
		fHitPoints = 0.0f;
		bKill = true;
	}
	else
	{
		fHitPoints = LTMIN(fHitPoints, pDestructible->GetMaxHitPoints());
		bKill = (fHitPoints < 1.0f);
	}

	CPlayerObj* pPlayer = dynamic_cast<CPlayerObj*>(pCharacter);
	if (pPlayer && pPlayer->IsGodMode())
		return;

	pDestructible->SetHitPoints(fHitPoints);
	if (!bKill)
		return;

	DamageStruct damage;
	damage.eType = DT_EXPLODE;
	damage.fDamage = 100000.0f;
	damage.vDir.Init(0.0f, 1.0f, 0.0f);
	damage.hDamager = m_hObject;
	damage.DoDamage(this, pCPStruct->m_hObject);
}
