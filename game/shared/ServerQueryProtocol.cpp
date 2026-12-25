// ----------------------------------------------------------------------- //
//
// MODULE  : ServerQueryProtocol.cpp
//
// PURPOSE : The packets of the retail server list (GameSpy QR2, and the QR1 text form) on the LAN.
//
// ----------------------------------------------------------------------- //

#include "ServerQueryProtocol.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace ServerQuery
{

namespace
{
	const uint8_t kMagic1 = 0xfe;
	const uint8_t kMagic2 = 0xfd;
	const uint8_t kPacketQuery = 0x00;
	const uint8_t kPacketEcho = 0x02;
	const uint8_t kPacketEchoReply = 0x05;
	const uint8_t kAllKeys = 0xff;
	const size_t kQueryHeaderSize = 7;
	const size_t kReplyHeaderSize = 5;
	// Retail OBJECT.LTO 0x10041183.
	const size_t kMaxEchoData = 32;

	const size_t kMaxValueLength = 64;
	const size_t kMaxPairs = 64;
	const size_t kMaxPlayers = 64;
	const size_t kMaxFields = 16;
	const size_t kMaxParsedLength = 128;

	const char* const kPlayerFields[] = { "player_", "score_", "ping_" };
	const int kNumPlayerFields = 3;

	// The key ids of the GameSpy protocol (table OBJECT.LTO 0x102c9838) and of retail Tron (0x10109900).
	struct KeyId { uint8_t nId; const char* sName; };
	const KeyId kKeyIds[] =
	{
		{ 1, "hostname" }, { 3, "gamever" }, { 4, "hostport" }, { 5, "mapname" }, { 6, "gametype" }, { 8, "numplayers" },
		{ 10, "maxplayers" }, { 11, "gamemode" }, { 12, "teamplay" }, { 13, "fraglimit" }, { 16, "timelimit" }, { 19, "password" },
		{ 21, "player_" }, { 22, "score_" }, { 24, "ping_" }, { 30, "modname" },
		{ 50, "friendlyfire" }, { 51, "matchpoints" }, { 52, "matchtime" }, { 53, "gamespermap" }, { 55, "aircontrol" },
		{ 56, "dedicated" }, { 57, "waitweaps" }, { 58, "autoaim" }, { 59, "cycletype" }, { 60, "traillength" }, { 61, "maxping" },
		{ 62, "killpoints" }, { 63, "deathpoints" }, { 64, "winpoints" }, { 65, "powerups" }, { 66, "runspeed" },
	};

	const char* GetKeyName(uint8_t nId)
	{
		for (const KeyId& key : kKeyIds)
		{
			if (key.nId == nId)
				return key.sName;
		}
		return "";
	}

	const char* const kTextQueries[] = { "\\basic\\", "\\info\\", "\\rules\\", "\\players\\", "\\status\\" };
	const char kTextEnd[] = "final\\\\queryid\\1.1";

	const char* const kGameTypeNames[] =
	{
		"Single", "SingleLightCycleCircuit", "SingleLightCycleCustom", "Cooperative", "Deathmatch",
		"DiscArena", "DiscTournament", "MultiplayerLightcycles", "TeamDeathmatch",
	};

	struct KeyList
	{
		bool					bAll = false;
		std::vector<uint8_t>	aKeys;
	};

	// A repeated key makes the reply larger than the query for free, so it makes the query invalid.
	bool ReadKeyList(const uint8_t*& p, const uint8_t* pEnd, KeyList& list)
	{
		if (p == pEnd)
			return false;
		uint8_t nCount = *p++;
		list.bAll = nCount == kAllKeys;
		if (list.bAll)
			return true;
		if ((size_t)(pEnd - p) < nCount)
			return false;
		for (int i = 0; i < nCount; i++)
		{
			if (std::find(list.aKeys.begin(), list.aKeys.end(), p[i]) != list.aKeys.end())
				return false;
			list.aKeys.push_back(p[i]);
		}
		p += nCount;
		return true;
	}

	bool ReadKeyLists(const uint8_t* pData, size_t nSize, KeyList aLists[3])
	{
		const uint8_t* p = pData + kQueryHeaderSize;
		const uint8_t* pEnd = pData + nSize;
		for (int i = 0; i < 3; i++)
		{
			if (!ReadKeyList(p, pEnd, aLists[i]))
				return false;
		}
		return p == pEnd;
	}

	bool IsTextQuery(const uint8_t* pData, size_t nSize)
	{
		uint32_t nSeen = 0;
		size_t nPos = 0;
		while (nPos < nSize)
		{
			bool bFound = false;
			for (int i = 0; i < 5 && !bFound; i++)
			{
				size_t nLength = strlen(kTextQueries[i]);
				if (nLength > nSize - nPos || memcmp(pData + nPos, kTextQueries[i], nLength) != 0)
					continue;
				if (nSeen & (1u << i))
					return false;
				nSeen |= 1u << i;
				nPos += nLength;
				bFound = true;
			}
			if (!bFound)
				return false;
		}
		return nSeen != 0;
	}

	// A backslash or a zero in a value would add pairs to the reply.
	std::string CleanValue(const std::string& sValue)
	{
		std::string sClean = sValue.substr(0, kMaxValueLength);
		for (char& c : sClean)
		{
			if (c == '\\')
				c = '/';
			else if ((uint8_t)c < 0x20 || (uint8_t)c == 0x7f)
				c = '?';
		}
		return sClean;
	}

	void AppendString(std::vector<uint8_t>& aOut, const std::string& s)
	{
		aOut.insert(aOut.end(), s.begin(), s.end());
		aOut.push_back(0);
	}

	void AppendCount(std::vector<uint8_t>& aOut, size_t nCount)
	{
		aOut.push_back((uint8_t)(nCount >> 8));
		aOut.push_back((uint8_t)nCount);
	}

	std::string GetPlayerField(const Player& player, const char* sField)
	{
		if (!strcmp(sField, "player_"))
			return CleanValue(player.sName);
		if (!strcmp(sField, "score_"))
			return std::to_string(player.nScore);
		if (!strcmp(sField, "ping_"))
			return std::to_string(player.nPing);
		return std::string();
	}

	std::vector<uint8_t> BuildInfoReply(const uint8_t* pData, const KeyList aLists[3], const Info& info)
	{
		std::vector<uint8_t> aOut;
		aOut.push_back(kPacketQuery);
		aOut.insert(aOut.end(), pData + 3, pData + kQueryHeaderSize);

		if (aLists[0].bAll)
		{
			for (const auto& pair : info.aPairs)
			{
				AppendString(aOut, pair.first);
				AppendString(aOut, CleanValue(pair.second));
			}
			aOut.push_back(0);
		}
		for (uint8_t nKey : aLists[0].aKeys)
			AppendString(aOut, CleanValue(info.GetString(GetKeyName(nKey))));

		if (aLists[1].bAll || !aLists[1].aKeys.empty())
		{
			std::vector<const char*> aFields;
			if (aLists[1].bAll)
				aFields.assign(kPlayerFields, kPlayerFields + kNumPlayerFields);
			for (uint8_t nKey : aLists[1].aKeys)
				aFields.push_back(GetKeyName(nKey));

			AppendCount(aOut, info.aPlayers.size());
			if (aLists[1].bAll)
			{
				for (const char* sField : aFields)
					AppendString(aOut, sField);
				aOut.push_back(0);
			}
			for (const Player& player : info.aPlayers)
			{
				for (const char* sField : aFields)
					AppendString(aOut, GetPlayerField(player, sField));
			}
		}

		// Retail reports no teams (OBJECT.LTO 0x1005e6e7).
		if (aLists[2].bAll || !aLists[2].aKeys.empty())
			AppendCount(aOut, 0);
		if (aLists[2].bAll)
			aOut.push_back(0);
		return aOut;
	}

	std::vector<uint8_t> BuildTextReply(const Info& info)
	{
		std::string s = "\\";
		for (const auto& pair : info.aPairs)
			s += pair.first + "\\" + CleanValue(pair.second) + "\\";
		for (const char* sField : kPlayerFields)
		{
			for (size_t i = 0; i < info.aPlayers.size(); i++)
				s += sField + std::to_string(i) + "\\" + GetPlayerField(info.aPlayers[i], sField) + "\\";
		}
		s += kTextEnd;
		return std::vector<uint8_t>(s.begin(), s.end());
	}

	uint32_t ReadKey(const uint8_t* p)
	{
		return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
	}

	void WriteKey(uint32_t nKey, uint8_t* p)
	{
		p[0] = (uint8_t)(nKey >> 24);
		p[1] = (uint8_t)(nKey >> 16);
		p[2] = (uint8_t)(nKey >> 8);
		p[3] = (uint8_t)nKey;
	}

	bool ReadString(const uint8_t*& p, const uint8_t* pEnd, std::string& s)
	{
		size_t nMax = std::min((size_t)(pEnd - p), kMaxParsedLength + 1);
		const void* pZero = nMax ? memchr(p, 0, nMax) : nullptr;
		if (!pZero)
			return false;
		s.assign((const char*)p, (const char*)pZero);
		p = (const uint8_t*)pZero + 1;
		for (char& c : s)
		{
			if ((uint8_t)c < 0x20 || (uint8_t)c == 0x7f)
				c = '?';
		}
		return true;
	}

	int ParseInt(const std::string& s, int nDefault)
	{
		char* pEnd = nullptr;
		long n = strtol(s.c_str(), &pEnd, 10);
		if (pEnd == s.c_str())
			return nDefault;
		return (int)std::max(-1000000000L, std::min(1000000000L, n));
	}

	// The host cuts a long reply. The complete players before the cut stay valid.
	void ReadPlayers(const uint8_t* p, const uint8_t* pEnd, Info& info)
	{
		if (pEnd - p < 2)
			return;
		size_t nCount = std::min((size_t)((p[0] << 8) | p[1]), kMaxPlayers);
		p += 2;

		std::vector<std::string> aFields;
		std::string sField;
		while (ReadString(p, pEnd, sField) && !sField.empty())
		{
			if (aFields.size() == kMaxFields)
				return;
			aFields.push_back(sField);
		}
		if (!sField.empty() || aFields.empty())
			return;

		for (size_t i = 0; i < nCount; i++)
		{
			Player player;
			for (const std::string& sName : aFields)
			{
				std::string sValue;
				if (!ReadString(p, pEnd, sValue))
					return;
				if (sName == "player_")
					player.sName = sValue;
				else if (sName == "score_")
					player.nScore = ParseInt(sValue, 0);
				else if (sName == "ping_")
					player.nPing = ParseInt(sValue, 0);
			}
			info.aPlayers.push_back(player);
		}
	}
}

void Info::Add(const char* sKey, const std::string& sValue)
{
	aPairs.push_back(std::make_pair(std::string(sKey), sValue));
}

void Info::Add(const char* sKey, int nValue)
{
	Add(sKey, std::to_string(nValue));
}

const std::string* Info::Find(const char* sKey) const
{
	for (const auto& pair : aPairs)
	{
		if (pair.first == sKey)
			return &pair.second;
	}
	return nullptr;
}

std::string Info::GetString(const char* sKey) const
{
	const std::string* pValue = Find(sKey);
	return pValue ? *pValue : std::string();
}

int Info::GetInt(const char* sKey, int nDefault) const
{
	const std::string* pValue = Find(sKey);
	return pValue ? ParseInt(*pValue, nDefault) : nDefault;
}

Query Classify(const uint8_t* pData, size_t nSize)
{
	if (!pData || nSize == 0 || nSize > kMaxQuerySize)
		return kQueryNone;
	if (pData[0] == '\\')
		return IsTextQuery(pData, nSize) ? kQueryText : kQueryNone;
	if (nSize < kQueryHeaderSize || pData[0] != kMagic1 || pData[1] != kMagic2)
		return kQueryNone;
	if (pData[2] == kPacketEcho)
		return kQueryEcho;
	KeyList aLists[3];
	if (pData[2] == kPacketQuery && ReadKeyLists(pData, nSize, aLists))
		return kQueryInfo;
	return kQueryNone;
}

std::vector<uint8_t> BuildReply(const uint8_t* pData, size_t nSize, const Info& info, bool* pCut)
{
	if (pCut)
		*pCut = false;
	Query eQuery = Classify(pData, nSize);
	if (eQuery == kQueryNone)
		return std::vector<uint8_t>();
	if (eQuery == kQueryEcho)
	{
		std::vector<uint8_t> aOut(1, kPacketEchoReply);
		aOut.insert(aOut.end(), pData + 3, pData + std::min(nSize, kQueryHeaderSize + kMaxEchoData));
		return aOut;
	}

	KeyList aLists[3];
	if (eQuery == kQueryInfo)
		ReadKeyLists(pData, nSize, aLists);

	// Retail cuts the packet in the middle of a value. The port leaves out the last players, then the last options.
	Info sent = info;
	while (true)
	{
		std::vector<uint8_t> aOut = eQuery == kQueryInfo ? BuildInfoReply(pData, aLists, sent) : BuildTextReply(sent);
		if (aOut.size() <= kMaxReplySize)
			return aOut;
		if (pCut)
			*pCut = true;
		if (!sent.aPlayers.empty())
			sent.aPlayers.pop_back();
		else if (!sent.aPairs.empty())
			sent.aPairs.pop_back();
		else
			return std::vector<uint8_t>();
	}
}

void BuildScan(uint32_t nKey, uint8_t aPacket[kScanSize])
{
	memset(aPacket, 0, kScanSize);
	aPacket[0] = kMagic1;
	aPacket[1] = kMagic2;
	aPacket[2] = kPacketEcho;
	WriteKey(nKey, aPacket + 3);
}

void BuildFullQuery(uint32_t nKey, uint8_t aPacket[kFullQuerySize])
{
	aPacket[0] = kMagic1;
	aPacket[1] = kMagic2;
	aPacket[2] = kPacketQuery;
	WriteKey(nKey, aPacket + 3);
	memset(aPacket + kQueryHeaderSize, kAllKeys, 3);
}

bool IsEchoReply(const uint8_t* pData, size_t nSize, uint32_t nKey)
{
	return nSize >= kReplyHeaderSize && pData[0] == kPacketEchoReply && ReadKey(pData + 1) == nKey;
}

bool ParseReply(const uint8_t* pData, size_t nSize, uint32_t nKey, Info& info)
{
	info = Info();
	if (nSize < kReplyHeaderSize || pData[0] != kPacketQuery || ReadKey(pData + 1) != nKey)
		return false;

	const uint8_t* p = pData + kReplyHeaderSize;
	const uint8_t* pEnd = pData + nSize;
	while (true)
	{
		std::string sKey, sValue;
		if (!ReadString(p, pEnd, sKey))
			return false;
		if (sKey.empty())
			break;
		if (!ReadString(p, pEnd, sValue) || info.aPairs.size() == kMaxPairs)
			return false;
		if (!info.Has(sKey.c_str()))
			info.Add(sKey.c_str(), sValue);
	}
	ReadPlayers(p, pEnd, info);
	return true;
}

bool IsLanAddress(const uint8_t a[4])
{
	return a[0] == 127 || a[0] == 10 || (a[0] == 172 && a[1] >= 16 && a[1] <= 31) || (a[0] == 192 && a[1] == 168) || (a[0] == 169 && a[1] == 254);
}

bool ReplyLimiter::Take(const uint8_t a[4], double fNow)
{
	if (m_fWindowStart < 0.0 || fNow - m_fWindowStart >= 1.0)
	{
		m_fWindowStart = fNow;
		m_nReplies = 0;
		m_aAddresses.clear();
	}
	if (m_nReplies >= kMaxPerSecond)
		return false;
	const uint32_t nAddress = (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
	for (std::pair<uint32_t, int>& entry : m_aAddresses)
	{
		if (entry.first != nAddress)
			continue;
		if (entry.second >= kMaxPerAddressPerSecond)
			return false;
		entry.second++;
		m_nReplies++;
		return true;
	}
	m_aAddresses.push_back(std::make_pair(nAddress, 1));
	m_nReplies++;
	return true;
}

const char* GetGameTypeName(uint8_t nRetailType)
{
	return nRetailType < sizeof(kGameTypeNames) / sizeof(kGameTypeNames[0]) ? kGameTypeNames[nRetailType] : "";
}

uint8_t FindGameType(const std::string& sName)
{
	for (uint8_t i = 0; i < sizeof(kGameTypeNames) / sizeof(kGameTypeNames[0]); i++)
	{
		if (sName == kGameTypeNames[i])
			return i;
	}
	return 0xff;
}

}
