// ----------------------------------------------------------------------- //
//
// MODULE  : MultiplayerMovement.cpp
//
// PURPOSE : The movement values that the host of a multiplayer game sets on the clients
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "MultiplayerMovement.h"
#include "VarTrack.h"

extern VarTrack g_vtInAirAccelMultiplier;
extern VarTrack g_vtFallDamageMinHeight;
extern VarTrack g_vtFallDamageMaxHeight;

namespace
{
	struct HostValue
	{
		VarTrack&	var;
		bool		bSet;
		float		fOwnValue;
	};

	HostValue s_AirAccel = { g_vtInAirAccelMultiplier, false, 0.0f };
	HostValue s_FallMin = { g_vtFallDamageMinHeight, false, 0.0f };
	HostValue s_FallMax = { g_vtFallDamageMaxHeight, false, 0.0f };

	void Set(HostValue& value, float fValue)
	{
		if (!value.bSet)
			value.fOwnValue = value.var.GetFloat();
		value.bSet = true;
		value.var.SetFloat(fValue);
	}

	void Restore(HostValue& value)
	{
		if (value.bSet)
			value.var.SetFloat(value.fOwnValue);
		value.bSet = false;
	}
}

// Retail CSHELL 0x1000dd6b (Disc Arena) and 0x1001049f (Derez): InAirAccelMultiplier = AirControl x 0.01.
void MultiplayerMovement::SetAirControl(uint8 nPercent)
{
	Set(s_AirAccel, (float)nPercent * 0.01f);
	g_pLTClient->CPrint("MultiplayerMovement: air control %d %%.", (int)nPercent);
}

// Retail CSHELL 0x100104fe..0x100106b0.
void MultiplayerMovement::SetDerezFallHeights()
{
	Set(s_FallMin, 450.0f);
	Set(s_FallMax, 750.0f);
}

void MultiplayerMovement::Restore()
{
	::Restore(s_AirAccel);
	::Restore(s_FallMin);
	::Restore(s_FallMax);
}
