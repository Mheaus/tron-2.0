// DeathmatchPowerup: a power-up of the retail Deathmatch worlds (ClassDef 0x102c5290 of the gamep5 OBJECT.LTO).

#ifndef __DEATHMATCH_POWERUP_H__
#define __DEATHMATCH_POWERUP_H__

#include "GameBase.h"
#include "Timer.h"

class DeathmatchPowerup : public GameBase
{
public:
	DeathmatchPowerup();
	~DeathmatchPowerup();

protected:
	uint32 EngineMessageFn(uint32 messageID, void* pData, LTFLOAT fData);
	bool OnTrigger(HOBJECT hSender, const CParsedMsg& cMsg);

private:
	void ReadProps();
	void InitialUpdate();
	void Update();
	void OnTouch(HOBJECT hToucher);
	void SetAvailable(bool bAvailable);
	void CreateTouchFX();
	std::string FXName(const char* szSuffix) const;

	std::string m_sType;
	int m_nType;
	std::string m_sPickupCommand;
	LTFLOAT m_fRespawnTime;
	bool m_bAllowInCustom;
	bool m_bAvailable;
	LTObjRef m_hPickupFX;
	CTimer m_RespawnTimer;
};

#endif
