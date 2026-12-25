// Tests of the server list packets: the retail layout, the limits, and random packets in both directions.
#include "ServerQueryProtocol.h"

#include <cstdio>
#include <cstring>
#include <random>

using namespace ServerQuery;
typedef std::vector<uint8_t> Bytes;

static int s_nFailed = 0;

#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); s_nFailed++; } } while (0)

static Bytes ToBytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

static Bytes FullQuery(uint32_t nKey)
{
	Bytes a(kFullQuerySize);
	BuildFullQuery(nKey, a.data());
	return a;
}

static Info MakeInfo(int nPlayers, size_t nNameLength)
{
	Info info;
	info.Add("hostname", std::string("A\\B\n%n"));
	info.Add("mapname", std::string("DM-01"));
	info.Add("numplayers", nPlayers);
	for (int i = 0; i < nPlayers; i++)
	{
		Player player;
		player.sName = std::string(nNameLength, 'a');
		player.nScore = -i;
		player.nPing = i;
		info.aPlayers.push_back(player);
	}
	return info;
}

static Query ClassifyBytes(const Bytes& a) { return Classify(a.data(), a.size()); }
static Bytes Reply(const Bytes& a, const Info& info) { return BuildReply(a.data(), a.size(), info); }

static void TestLayout()
{
	const Info info = MakeInfo(1, 2);
	const char kExpected[] = "\0\x01\x02\x03\x04" "hostname\0A/B?%n\0mapname\0DM-01\0numplayers\0" "1\0\0"
		"\0\x01player_\0score_\0ping_\0\0aa\0" "0\0" "0\0" "\0\0";
	CHECK(Reply(FullQuery(0x01020304), info) == Bytes(kExpected, kExpected + sizeof(kExpected)));

	const char kText[] = "\\hostname\\A/B?%n\\mapname\\DM-01\\numplayers\\1\\player_0\\aa\\score_0\\0\\ping_0\\0\\final\\\\queryid\\1.1";
	CHECK(Reply(ToBytes("\\status\\"), info) == ToBytes(kText));

	const uint8_t aPartial[] = { 0xfe, 0xfd, 0, 1, 2, 3, 4, 2, 5, 99, 1, 22, 0 };
	const char kPartial[] = "\0\x01\x02\x03\x04" "DM-01\0\0\0\x01" "0";
	CHECK(BuildReply(aPartial, sizeof(aPartial), info) == Bytes(kPartial, kPartial + sizeof(kPartial)));

	uint8_t aScan[kScanSize];
	BuildScan(0xdeadbeef, aScan);
	Bytes aEcho = BuildReply(aScan, kScanSize, Info());
	CHECK(aEcho.size() == 6 && IsEchoReply(aEcho.data(), aEcho.size(), 0xdeadbeef) && !IsEchoReply(aEcho.data(), aEcho.size(), 1));
}

static void TestRoundTrip()
{
	Bytes aReply = Reply(FullQuery(7), MakeInfo(16, 20));
	Info info;
	CHECK(ParseReply(aReply.data(), aReply.size(), 7, info));
	CHECK(info.GetString("mapname") == "DM-01" && info.GetInt("numplayers") == 16 && info.aPlayers.size() == 16);
	CHECK(info.aPlayers[3].nScore == -3 && info.aPlayers[3].nPing == 3);
	CHECK(!ParseReply(aReply.data(), aReply.size(), 8, info));
	CHECK(info.aPairs.empty());
}

static void TestLimits()
{
	for (const char* s : { "", "\\", "\\\\", "\\status", "\\status\\x", "\\status\\\\status\\", "\\echo\\test", "\\secure\\abc", ";", "x\\status\\" })
		CHECK(ClassifyBytes(ToBytes(s)) == kQueryNone);
	for (const char* s : { "\\basic\\", "\\info\\", "\\rules\\", "\\players\\", "\\status\\", "\\basic\\\\info\\" })
		CHECK(ClassifyBytes(ToBytes(s)) == kQueryText);

	Bytes aFull = FullQuery(1);
	for (size_t n = 0; n < aFull.size(); n++)
		CHECK(Classify(aFull.data(), n) == kQueryNone);
	aFull.push_back(0);
	CHECK(ClassifyBytes(aFull) == kQueryNone);
	const uint8_t aTwice[] = { 0xfe, 0xfd, 0, 1, 2, 3, 4, 2, 5, 5, 0, 0 };
	CHECK(Classify(aTwice, sizeof(aTwice)) == kQueryNone);
	for (uint8_t nType = 0; nType != 255; nType++)
	{
		const uint8_t aOther[] = { 0xfe, 0xfd, nType, 1, 2, 3, 4 };
		CHECK(Classify(aOther, sizeof(aOther)) == (nType == 2 ? kQueryEcho : kQueryNone));
	}
	Bytes aLarge(8192, 0xff);
	aLarge[0] = 0xfe; aLarge[1] = 0xfd; aLarge[2] = 2;
	CHECK(ClassifyBytes(aLarge) == kQueryNone);
	aLarge.resize(kMaxQuerySize);
	CHECK(Reply(aLarge, Info()).size() == 37);

	const Info large = MakeInfo(200, 500);
	bool bCut = false;
	const Bytes aQuery = FullQuery(1);
	Bytes aReply = BuildReply(aQuery.data(), aQuery.size(), large, &bCut);
	CHECK(bCut);
	BuildReply(aQuery.data(), aQuery.size(), MakeInfo(16, 8), &bCut);
	CHECK(!bCut);
	Info info;
	CHECK(aReply.size() <= kMaxReplySize && ParseReply(aReply.data(), aReply.size(), 1, info));
	CHECK(!info.aPlayers.empty() && info.aPlayers.size() == (size_t)((aReply[5 + 46] << 8) | aReply[5 + 47]));
	Bytes aText = Reply(ToBytes("\\status\\"), large);
	CHECK(aText.size() <= kMaxReplySize && std::string(aText.end() - 11, aText.end()) == "queryid\\1.1");

	std::string sPairs("\0\0\0\0\1", 5);
	for (int i = 0; i < 2000; i++)
		sPairs += "k" + std::to_string(i) + std::string("\0v\0", 3);
	Bytes aPairs = ToBytes(sPairs + std::string(1, '\0'));
	CHECK(!ParseReply(aPairs.data(), aPairs.size(), 1, info));
	Bytes aLong = ToBytes(std::string("\0\0\0\0\1hostname\0", 14) + std::string(5000, 'x') + std::string("\0\0", 2));
	CHECK(!ParseReply(aLong.data(), aLong.size(), 1, info));

	const std::string sPlayers = std::string("\0\0\0\0\1\0\xff\xffplayer_\0\0", 17);
	Bytes aPlayers = ToBytes(sPlayers + std::string(5000, '\0'));
	CHECK(ParseReply(aPlayers.data(), aPlayers.size(), 1, info) && info.aPlayers.size() == 64);
	const std::string sInt = std::string("\0\0\0\0\1maxping\0" "99999999999999999999\0", 34) + std::string("a\0-5x\0b\0\0\0", 10);
	CHECK(ParseReply((const uint8_t*)sInt.data(), sInt.size(), 1, info));
	CHECK(info.GetInt("maxping") == 1000000000 && info.GetInt("a") == -5 && info.GetInt("b", 9) == 9 && info.GetInt("c", 4) == 4);
}

static void TestAddresses()
{
	const uint8_t aLan[][4] = { { 127, 0, 0, 1 }, { 10, 1, 2, 3 }, { 172, 16, 0, 1 }, { 172, 31, 9, 9 }, { 192, 168, 1, 3 }, { 169, 254, 1, 1 } };
	const uint8_t aOther[][4] = { { 8, 8, 8, 8 }, { 172, 15, 0, 1 }, { 172, 32, 0, 1 }, { 192, 169, 0, 1 }, { 100, 64, 0, 1 }, { 0, 0, 0, 0 }, { 255, 255, 255, 255 } };
	for (const auto& a : aLan) CHECK(IsLanAddress(a));
	for (const auto& a : aOther) CHECK(!IsLanAddress(a));
	CHECK(FindGameType("DiscArena") == 5 && FindGameType("") == 0xff && FindGameType("Single%n") == 0xff && !strcmp(GetGameTypeName(9), ""));
}

// The buffers have the exact size, so that the address sanitizer finds each read after the end.
static void TestReplyLimiter()
{
	ReplyLimiter limiter;
	const uint8_t aFlood[4] = { 192, 168, 1, 10 };
	int nFlood = 0;
	for (int i = 0; i < 20000; i++) nFlood += limiter.Take(aFlood, 5.0 + i * 0.00004);
	CHECK(nFlood == ReplyLimiter::kMaxPerAddressPerSecond);

	const uint8_t aPlayer[4] = { 192, 168, 1, 11 };
	for (int i = 0; i < ReplyLimiter::kMaxPerAddressPerSecond; i++) CHECK(limiter.Take(aPlayer, 5.9));
	CHECK(!limiter.Take(aPlayer, 5.9));
	CHECK(limiter.Take(aFlood, 6.0));

	int nTotal = 0;
	for (int i = 0; i < 1000; i++)
	{
		const uint8_t aOther[4] = { 10, 0, (uint8_t)(i >> 8), (uint8_t)i };
		nTotal += limiter.Take(aOther, 8.0);
	}
	CHECK(nTotal == ReplyLimiter::kMaxPerSecond);
	CHECK(limiter.Take(aFlood, 9.0));
}

static void TestRandom()
{
	std::mt19937 rng(20261225);
	const Info info = MakeInfo(16, 40);
	const Bytes aGood = Reply(FullQuery(0), info);
	int nAnswered = 0;
	for (int i = 0; i < 300000; i++)
	{
		Bytes a(rng() % 160);
		for (uint8_t& c : a) c = (uint8_t)(rng() % 3 ? rng() : rng() % 4);
		if (a.size() > 2 && i % 2) { a[0] = 0xfe; a[1] = 0xfd; a[2] = (uint8_t)(rng() % 3); }
		Bytes aReply = Reply(a, info);
		CHECK(aReply.size() <= kMaxReplySize);
		nAnswered += !aReply.empty();

		Bytes b = aGood;
		for (int n = rng() % 20; n > 0; n--) b[rng() % b.size()] = (uint8_t)rng();
		b.resize(rng() % (b.size() + 1));
		b.shrink_to_fit();
		Info parsed;
		if (!ParseReply(b.data(), b.size(), 0, parsed))
			continue;
		CHECK(parsed.aPairs.size() <= 64 && parsed.aPlayers.size() <= 64);
	}
	printf("random packets: 300000 each way, %d answered\n", nAnswered);
}

int main()
{
	TestLayout();
	TestRoundTrip();
	TestLimits();
	TestAddresses();
	TestReplyLimiter();
	TestRandom();
	printf("%d check(s) failed\n", s_nFailed);
	return s_nFailed != 0;
}
