// ----------------------------------------------------------------------- //
//
// MODULE  : ServerQueryProtocol.h
//
// PURPOSE : The packets of the retail server list (GameSpy QR2, and the QR1 text form) on the LAN.
//           This file uses the standard library only, so that tests/ServerQuery can run it alone.
//
// ----------------------------------------------------------------------- //

#ifndef __SERVER_QUERY_PROTOCOL_H__
#define __SERVER_QUERY_PROTOCOL_H__

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ServerQuery
{
	const size_t kMaxQuerySize = 128;
	const size_t kMaxReplySize = 1400;
	const size_t kScanSize = 8;
	const size_t kFullQuerySize = 10;
	// Retail CSHELL 0x100698f7: the client scans the network port and the 20 ports after it.
	const int kNumScanPorts = 21;

	struct Player
	{
		std::string	sName;
		int			nScore = 0;
		int			nPing = 0;
	};

	typedef std::vector<std::pair<std::string, std::string> > PairList;

	struct Info
	{
		PairList			aPairs;
		std::vector<Player>	aPlayers;

		void		Add(const char* sKey, const std::string& sValue);
		void		Add(const char* sKey, int nValue);
		bool		Has(const char* sKey) const { return Find(sKey) != nullptr; }
		std::string	GetString(const char* sKey) const;
		int			GetInt(const char* sKey, int nDefault = 0) const;

	private:
		const std::string*	Find(const char* sKey) const;
	};

	enum Query
	{
		kQueryNone,
		kQueryEcho,
		kQueryInfo,
		kQueryText,
	};

	// Host. A packet that is not exactly a known query is kQueryNone and must get no reply.
	Query	Classify(const uint8_t* pData, size_t nSize);
	// Returns the reply to a packet that Classify accepts. kQueryEcho does not read the info.
	// Sets *pCut if the reply leaves out players or options to stay below kMaxReplySize.
	std::vector<uint8_t>	BuildReply(const uint8_t* pData, size_t nSize, const Info& info, bool* pCut = nullptr);

	// Client.
	void	BuildScan(uint32_t nKey, uint8_t aPacket[kScanSize]);
	void	BuildFullQuery(uint32_t nKey, uint8_t aPacket[kFullQuerySize]);
	bool	IsEchoReply(const uint8_t* pData, size_t nSize, uint32_t nKey);
	// Returns false for a malformed packet, for a packet above the limits, and for another key.
	bool	ParseReply(const uint8_t* pData, size_t nSize, uint32_t nKey, Info& info);

	// Loopback, private (RFC 1918) and link-local addresses. The query never leaves these networks.
	bool	IsLanAddress(const uint8_t aAddress[4]);

	// Host. A reply is larger than its query. The two limits keep a flood of queries from becoming a larger flood of
	// replies, and one address cannot use the replies of the other players. Retail has no limit.
	class ReplyLimiter
	{
	public:
		static const int kMaxPerSecond = 40;
		static const int kMaxPerAddressPerSecond = 8;

		bool	Take(const uint8_t aAddress[4], double fNow);

	private:
		double	m_fWindowStart = -1.0;
		int		m_nReplies = 0;
		// Not more than kMaxPerSecond entries: each entry has one reply or more.
		std::vector<std::pair<uint32_t, int> >	m_aAddresses;
	};

	// The game type names of the retail protocol (OBJECT.LTO 0x102ed85c), by retail game type value.
	const char*	GetGameTypeName(uint8_t nRetailType);
	// Returns 0xff for an unknown name.
	uint8_t		FindGameType(const std::string& sName);
}

#endif // __SERVER_QUERY_PROTOCOL_H__
