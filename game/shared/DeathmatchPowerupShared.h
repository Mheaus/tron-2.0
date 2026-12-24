// The power-up types of the retail Deathmatch worlds. The order is the type table of the
// retail OBJECT.LTO (0x102c5408) and CSHELL (0x10214208): the server sends the index.

#ifndef __DEATHMATCH_POWERUP_SHARED_H__
#define __DEATHMATCH_POWERUP_SHARED_H__

namespace DMPowerup
{
	enum Type
	{
		kBall, kBallLauncher, kDrunkenDims, kSuffusion, kLOL, kPranksterBit, kBlaster, kCluster, kSequencer,
		kSubmask, kTruncatePlate, kPeripheralSeal, kSupportSafeguard, kBaseDamping,
		kPowerBlock, kCorrode, kProfiler, kTriangulate, kMegahurtz, kPrimitiveCharge,
		kHealthDownload, kEnergyDownload, kPowerDownload,
		kNumTypes,
		kLastWeapon = kSequencer
	};

	// The world Type property, the effect names and the subroutine names of the client.
	static const char* const kTypeNames[kNumTypes] =
	{
		"Ball", "Ball_Launcher", "Drunken_Dims", "Suffusion", "LOL", "Prankster_Bit", "Blaster", "Cluster", "Sequencer",
		"Submask", "Truncate_Plate", "Peripheral_Seal", "Support_Safeguard", "Base_Damping",
		"PowerBlock", "Corrode", "Profiler", "Triangulate", "Megahurtz", "Primitive_Charge",
		"HealthDownload", "EnergyDownload", "PowerDownload"
	};

	// The weapon of each weapon type (OBJECT.LTO 0x102c5464, CSHELL 0x10214264).
	static const char* const kWeaponNames[kLastWeapon + 1] =
	{
		"Ball", "BallLauncher", "DrunkenDims", "Suffusion", "LOL", "PranksterBit", "Blaster", "Cluster", "Sequencer"
	};

	// Message MID_DISC_ARENA, sub 0x96, u8 type: the server tells the client that the player took a power-up.
	const uint8 kPickupSub = 0x96;

	// Retail 0x10019850: a case-insensitive match of the world Type property. -1 if no type matches.
	inline int TypeFromName(const char* pszName)
	{
		if (!pszName)
			return -1;
		for (int i = 0; i < kNumTypes; ++i)
		{
			if (!stricmp(pszName, kTypeNames[i]))
				return i;
		}
		return -1;
	}
}

#endif
