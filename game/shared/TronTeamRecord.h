#ifndef __TRON_TEAM_RECORD_H__
#define __TRON_TEAM_RECORD_H__

#include "iltmessage.h"
#include "MsgIDs.h"
#include <vector>

// The team record of message 122 (MID_TEAM_UPDATE). Retail server OBJECT.LTO 0x10132de0..0x101330c0,
// client CSHELL 0x100f11d0..0x100f1410. The field names come from what the retail rules add to them.
struct TronTeamRecord
{
	enum
	{
		kNumTeams = 17,
		kSpectatorTeam = 16,
	};

	uint8				nId;
	uint8				nState;			// +0x04: 1 after a reset.
	int16				nScore;			// +0x0c: Derez kill rule 0x100defd0, DA match wins 0x1004891d, LC race wins 0x10055d5e.
	int16				nLosses;		// +0x0e: DA match losses 0x1004895b.
	uint8				nMaxMembers;	// +0x10
	uint8				nFlags;			// +0x11
	int16				nPoints;		// +0x12: Light Cycles points (0x10132f60).
	std::vector<uint32>	lstMembers;

	TronTeamRecord() : nId(0xff), nMaxMembers(0), nFlags(0) { Reset(); }

	// Retail 0x10132df0.
	void Reset()
	{
		nState = 1;
		nScore = 0;
		nLosses = 0;
		nPoints = 0;
	}

	// Retail 0x10132e60.
	void Write(ILTMessage_Write* pMsg) const
	{
		pMsg->Writeuint8(nId);
		pMsg->Writeuint8(nState);
		pMsg->Writeint16(nScore);
		pMsg->Writeint16(nLosses);
		pMsg->Writeuint8(nMaxMembers);
		pMsg->Writeuint8(nFlags);
		pMsg->Writeint16(nPoints);
		pMsg->Writeuint8((uint8)lstMembers.size());
		for (size_t i = 0; i < lstMembers.size(); i++)
			pMsg->Writeuint32(lstMembers[i]);
	}

	// Retail 0x100f12b0.
	void Read(ILTMessage_Read* pMsg)
	{
		nId = pMsg->Readuint8();
		nState = pMsg->Readuint8();
		nScore = pMsg->Readint16();
		nLosses = pMsg->Readint16();
		nMaxMembers = pMsg->Readuint8();
		nFlags = pMsg->Readuint8();
		nPoints = pMsg->Readint16();
		const uint8 nCount = pMsg->Readuint8();
		lstMembers.resize(nCount);
		for (uint8 i = 0; i < nCount; i++)
			lstMembers[i] = pMsg->Readuint32();
	}

	// Retail 0x101330c0: message 122, one bit 0 (a team update), then the record.
	void WriteUpdate(ILTMessage_Write* pMsg) const
	{
		pMsg->Writeuint8(MID_TEAM_UPDATE);
		pMsg->Writebool(false);
		Write(pMsg);
	}
};

// The player record of message 122, bit 1. Retail server OBJECT.LTO 0x10132c53 and 0x10132a50 (player stats +0x14..+0x18),
// client CSHELL 0x100bea6f and 0x100f1190. In game type 7 retail sends the light cycle counts in place of these fields.
struct TronPlayerRecord
{
	// The states of a player (player stats +0x18).
	enum State
	{
		kInPlay = 0,
		kWaitMatch = 1,
		kOut = 2,		// On no team, out of the tournament, or no game runs.
		kInMatch = 3,	// In a match, but dead or before the point starts.
	};

	uint32	nClientId;
	int16	nGameWins;
	int16	nDerezzes;
	uint8	nState;

	void WriteUpdate(ILTMessage_Write* pMsg) const
	{
		pMsg->Writeuint8(MID_TEAM_UPDATE);
		pMsg->Writebool(true);
		pMsg->Writeuint32(nClientId);
		pMsg->Writeint16(nGameWins);
		pMsg->Writeint16(nDerezzes);
		pMsg->Writeuint8(nState);
	}

	void Read(ILTMessage_Read* pMsg)
	{
		nClientId = pMsg->Readuint32();
		nGameWins = pMsg->Readint16();
		nDerezzes = pMsg->Readint16();
		nState = pMsg->Readuint8();
	}
};

#endif // __TRON_TEAM_RECORD_H__
