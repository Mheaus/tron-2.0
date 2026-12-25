// ----------------------------------------------------------------------- //
//
// MODULE  : LanServerQuery.h
//
// PURPOSE : The client asks the hosts of the LAN for their server info
//           (retail CSHELL 0x100569c0 scan, 0x10054f60 query)
//
// ----------------------------------------------------------------------- //

#ifndef __LAN_SERVER_QUERY_H__
#define __LAN_SERVER_QUERY_H__

#include "ServerQueryProtocol.h"
#include <chrono>

class CLanServerQuery
{
public:
	struct Server
	{
		std::string			sHost;
		uint16_t			nPort = 0;
		uint32_t			nPing = 0;
		ServerQuery::Info	info;
	};

	CLanServerQuery() {}
	~CLanServerQuery() { Stop(); }
	CLanServerQuery(const CLanServerQuery&) = delete;
	CLanServerQuery& operator=(const CLanServerQuery&) = delete;

	// Sends the scan to the broadcast address, from nPort to the last scan port. Each host that answers gets a query.
	bool	StartScan(uint16_t nPort);
	// Asks one host. Refuses an address that is not on the LAN.
	bool	QueryServer(const std::string& sHost, uint16_t nPort);
	void	Stop();

	// Returns the complete answers since the last call. Never waits.
	std::vector<Server>	Poll();
	bool	IsBusy() const { return m_nSocket >= 0; }

	// The reason of the last failure, or the hosts that did not answer in time. Each text is returned once.
	std::string	TakeMessage();

private:
	typedef std::chrono::steady_clock Clock;

	struct Request
	{
		uint8_t				aAddress[4];
		uint16_t			nPort;
		Clock::time_point	sent;
		bool				bDone;
	};

	bool	OpenSocket();
	bool	Send(const uint8_t aAddress[4], uint16_t nPort, const uint8_t* pData, size_t nSize);
	bool	SendQuery(const uint8_t aAddress[4], uint16_t nPort);
	Request*	FindRequest(const uint8_t aAddress[4], uint16_t nPort);
	void	AddMessage(const std::string& sText);

	int					m_nSocket = -1;
	uint32_t			m_nKey = 0;
	bool				m_bScan = false;
	Clock::time_point	m_ScanStart;
	std::vector<Request>	m_aRequests;
	std::string			m_sMessage;
};

#endif // __LAN_SERVER_QUERY_H__
