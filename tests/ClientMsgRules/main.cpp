// Tests the rules for the messages of a remote player (game/shared/ClientMsgRules.h).

#include "ClientMsgRules.h"
#include "PasswordTries.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <random>

using namespace ClientMsgRules;

static int s_nFailed = 0;

static void Check(bool bOk, const char* szWhat)
{
	if (!bOk)
	{
		printf("FAIL %s\n", szWhat);
		s_nFailed++;
	}
}

// Five wrong passwords from one address, then it waits for a minute. Other addresses do not wait.
static void TestPasswordTries()
{
	CPasswordTries tries;
	for (int i = 0; i < CPasswordTries::kMaxWrong; i++)
	{
		Check(!tries.IsBlocked(1, 10.0 + i), "an address waits too early");
		tries.OnWrong(1, 10.0 + i);
	}
	Check(tries.IsBlocked(1, 15.0), "an address with five wrong passwords does not wait");
	Check(!tries.IsBlocked(2, 15.0), "another address waits");
	Check(tries.IsBlocked(1, 73.9), "the wait is too short");
	Check(!tries.IsBlocked(1, 74.1), "the wait does not end");

	tries.OnWrong(3, 100.0);
	tries.OnWrong(3, 100.0);
	tries.OnRight(3);
	for (int i = 0; i < CPasswordTries::kMaxWrong - 1; i++)
		tries.OnWrong(3, 101.0);
	Check(!tries.IsBlocked(3, 101.0), "the right password does not clear the count");

	for (uint32_t i = 0; i < 10000; i++)
		tries.OnWrong(1000 + i, 200.0);
	Check(!tries.IsBlocked(1000, 200.0), "one wrong password makes an address wait");
}

int main()
{
	TestPasswordTries();

	const float fNaN = std::numeric_limits<float>::quiet_NaN();
	const float fInf = std::numeric_limits<float>::infinity();

	// A remote player plays, talks and changes its own team.
	const uint8_t aPlayer[] = { MID_PLAYER_UPDATE, MID_WEAPON_FIRE, MID_WEAPON_CHANGE, MID_WEAPON_RELOAD, MID_PLAYER_MESSAGE, MID_PLAYER_ACTIVATE, MID_PLAYER_CLIENTMSG,
		MID_PLAYER_RESPAWN, MID_PLAYER_MULTIPLAYER_INIT, MID_PLAYER_INFOCHANGE, MID_CLIENT_LOADED, MID_HANDSHAKE, MID_OBJECT_MESSAGE, MID_PROJECTILE, MID_DISC_ARENA,
		MID_LIGHT_CYCLE_INFO, MID_EXIT_LEVEL, MID_SAVE_DATA, MID_CLIENT_READY_FOR_AUTOLOAD, MID_PLAYER_USE_ENERGY, MID_COMPILE, MID_FRAG_SELF, MID_SCMD };
	for (uint8_t nMessage : aPlayer)
		Check(!IsHostOnly(nMessage), "a message of play is refused");

	const uint8_t aHost[] = { MID_START_GAME, MID_START_LEVEL, MID_MULTIPLAYER_OPTIONS, MID_PLAYER_CHEAT, MID_PLAYER_TELEPORT, MID_GAME_PAUSE, MID_GAME_UNPAUSE, MID_CONSOLE_TRIGGER,
		MID_CONSOLE_COMMAND, MID_DIFFICULTY, MID_ADD_GOAL, MID_REMOVE_GOAL, MID_OBJECT_ALPHA, MID_SAVE_GAME, MID_LOAD_GAME, MID_GADGETTARGET, MID_SEARCH, MID_DECISION };
	for (uint8_t nMessage : aHost)
	{
		Check(IsHostOnly(nMessage), "a message of the host is allowed");
		Check(!IsAllowedBeforeHandshake(nMessage), "a message of the host is allowed before the handshake");
	}
	Check(!IsAllowedBeforeHandshake(MID_PLAYER_MULTIPLAYER_INIT), "a player enters before the handshake");
	Check(IsAllowedBeforeHandshake(MID_HANDSHAKE), "the handshake is refused");

	Check(GetObjectMessage(MID_UTILITY_SUBROUTINE) == kObjectMessage_OwnPlayer, "the subroutines of another player");
	Check(GetObjectMessage(MID_QUERY_TARGET_PROPERTIES) == kObjectMessage_Any, "a question about a target");
	Check(IsClientProjectileMessage(MPROJ_RETURN), "the disc does not come back");
	Check(!IsClientProjectileMessage(MPROJ_RETURNED), "a client gives itself ammunition");

	Check(!InRange(fNaN, 0.0f, 1.0f) && !InRange(fInf, 0.0f, 1.0f) && InRange(0.5f, 0.0f, 1.0f), "InRange");
	Check(LimitTo(fNaN, 0.0f, 1.0f, 0.25f) == 0.25f && LimitTo(-fInf, 0.0f, 1.0f, 0.25f) == 0.25f, "LimitTo without a number");
	Check(LimitTo(9.0f, 0.0f, 1.0f, 0.0f) == 1.0f && LimitTo(-9.0f, 0.0f, 1.0f, 0.5f) == 0.0f, "LimitTo");

	// Random bits stay inside the limits.
	std::mt19937 random(20261231);
	for (int i = 0; i < 200000; i++)
	{
		const uint32_t nBits = random();
		float fValue;
		memcpy(&fValue, &nBits, sizeof(fValue));
		const float fLimited = LimitTo(fValue, -2.0f, 3.0f, 0.0f);
		Check(fLimited >= -2.0f && fLimited <= 3.0f, "LimitTo with random bits");
		const uint32_t nServer = 10000 + random() % 100000000;
		const int32_t nOffset = (int32_t)(LimitShotTime(nBits, nServer) - nServer);
		Check(nOffset <= kShotEarly && nOffset >= -kShotLate, "the time of a shot is outside of the window");
		Check(GetObjectMessage(1000 + nBits % 100) == kObjectMessage_Refused, "a message of one object to another one is allowed");
	}

	// Invented times give no more shots than the window has room for.
	uint32_t nLast = 0;
	int nShots = 0;
	for (uint32_t i = 0; i < 1000; i++)
	{
		const uint32_t nShot = LimitShotTime(50000 + i * 100000, 50000 + i);
		if (nShot - nLast >= 250)
		{
			nLast = nShot;
			nShots++;
		}
	}
	Check(nShots <= 7, "invented times give a faster weapon");

	if (s_nFailed == 0)
		printf("testClientMsgRules: ok\n");
	return s_nFailed ? 1 : 0;
}
