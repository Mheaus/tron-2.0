#ifndef __LIGHT_CYCLE_MP_SHARED_H__
#define __LIGHT_CYCLE_MP_SHARED_H__

// The sub ids of message 200 (MID_DISC_ARENA) in the multiplayer light cycle game. Retail CSHELL 0x100afce2 sends
// message 200 to the light cycle handler 0x100172a0 in game type 7. The sub ids and their fields are the retail ones,
// except where a line says so.
enum LightCycleMPSubId
{
	kLCMP_RaceStart = 0x15,			// S->C float time left (0 without a time limit), uint8 race. Client 0x10017500, CRES 3469.
	kLCMP_State = 0x16,				// S->C uint8 racers, uint16 seconds to the race. Client 0x10017580, CRES 3478, and 3470 on the timer.
	kLCMP_RacerReady = 0x17,		// S->C the client races in the next race. Client 0x10018250.
	kLCMP_RaceResult = 0x18,		// S->C uint16 seconds, uint8 race, uint8 winner team, uint8 riders left. Client 0x10017670, CRES 3479, 3474, 3473.
	kLCMP_GameResult = 0x19,		// S->C uint16 seconds, uint8 reason, uint8 winner team, uint8 tied teams. Client 0x100178b0, CRES 3480, 3485.
	kLCMP_JoinedInProgress = 0x1e,	// S->C the client waits for the next race. Client 0x10017b20, CRES 2566.
	kLCMP_SkipRequest = 0x20,		// C->S a racer asks to skip the wait. Client 0x10017c30, server 0x100560ae.
	kLCMP_Spectator = 0x21,			// S->C bool: the client watches. Client 0x10017d40.
	kLCMP_TeamEliminated = 0x24,	// S->C uint32 team. Client 0x10018290.
	kLCMP_TimeWarning = 0x25,		// S->C uint8 seconds left in the game. Client 0x10018320, CRES 3490.
	kLCMP_LastRace = 0x26,			// S->C uint8 leading team, uint8 teams tied with it. Client 0x10018390, CRES 3476, 3477.
	kLCMP_NearWin = 0x27,			// S->C uint8 team, uint16 points to the limit. Client 0x10018550, CRES 3472.
	kLCMP_TeamTable = 0x50,			// S->C uint8 teams, uint8 max team size. Server 0x101335f0, client 0x10017f60.
	kLCMP_TeamChange = 0x51,		// C->S and S->C uint32 client id, uint8 team (16: no team). Client 0x10017fb0.
	kLCMP_PingTooHigh = 0x53,		// S->C uint16 ping, uint16 max ping. Client 0x10017da0.
};

#endif // __LIGHT_CYCLE_MP_SHARED_H__
