// ----------------------------------------------------------------------- //
//
// MODULE  : LanServerQuery.cpp
//
// PURPOSE : The client asks the hosts of the LAN for their server info
//
// ----------------------------------------------------------------------- //

#include "LanServerQuery.h"

#include <algorithm>
#include <cstdio>
#include <random>

// A browser and the Windows build have no implementation of the socket functions here.
#if !defined(__EMSCRIPTEN__) && !defined(_WIN32)
#define LAN_QUERY_SOCKETS 1
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
	// Retail CSHELL 0x10056f94 and 0x100553cb.
	const std::chrono::milliseconds kScanTime(2000);
	const std::chrono::milliseconds kQueryTime(2500);
	const size_t kMaxServers = 64;
	// The limit keeps a flood of packets from holding the frame.
	const int kMaxPacketsPerPoll = 256;

	std::string FormatAddress(const uint8_t a[4])
	{
		char sz[16];
		snprintf(sz, sizeof(sz), "%d.%d.%d.%d", a[0], a[1], a[2], a[3]);
		return sz;
	}
}

void CLanServerQuery::AddMessage(const std::string& sText)
{
	if (!m_sMessage.empty())
		m_sMessage += "; ";
	m_sMessage += sText;
}

std::string CLanServerQuery::TakeMessage()
{
	std::string s;
	s.swap(m_sMessage);
	return s;
}

CLanServerQuery::Request* CLanServerQuery::FindRequest(const uint8_t aAddress[4], uint16_t nPort)
{
	for (Request& request : m_aRequests)
	{
		if (std::equal(aAddress, aAddress + 4, request.aAddress) && request.nPort == nPort)
			return &request;
	}
	return nullptr;
}

#ifdef LAN_QUERY_SOCKETS

bool CLanServerQuery::OpenSocket()
{
	Stop();
	m_nSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	int nOn = 1;
	if (m_nSocket < 0 || setsockopt(m_nSocket, SOL_SOCKET, SO_BROADCAST, &nOn, sizeof(nOn)) != 0
		|| fcntl(m_nSocket, F_SETFL, fcntl(m_nSocket, F_GETFL, 0) | O_NONBLOCK) != 0)
	{
		AddMessage(std::string("no UDP socket: ") + strerror(errno));
		Stop();
		return false;
	}
	m_nKey = std::random_device()();
	return true;
}

void CLanServerQuery::Stop()
{
	if (m_nSocket >= 0)
		close(m_nSocket);
	m_nSocket = -1;
	m_bScan = false;
	m_aRequests.clear();
}

bool CLanServerQuery::Send(const uint8_t aAddress[4], uint16_t nPort, const uint8_t* pData, size_t nSize)
{
	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(nPort);
	memcpy(&addr.sin_addr, aAddress, 4);
	if (sendto(m_nSocket, pData, nSize, 0, (sockaddr*)&addr, sizeof(addr)) == (ssize_t)nSize)
		return true;
	AddMessage("send to " + FormatAddress(aAddress) + ":" + std::to_string(nPort) + " fails: " + strerror(errno));
	return false;
}

bool CLanServerQuery::StartScan(uint16_t nPort)
{
	if (!OpenSocket())
		return false;
	uint8_t aScan[ServerQuery::kScanSize];
	ServerQuery::BuildScan(m_nKey, aScan);
	const uint8_t aBroadcast[4] = { 255, 255, 255, 255 };
	for (int i = 0; i < ServerQuery::kNumScanPorts && nPort + i <= 65535; i++)
	{
		if (!Send(aBroadcast, (uint16_t)(nPort + i), aScan, sizeof(aScan)))
		{
			Stop();
			return false;
		}
	}
	m_bScan = true;
	m_ScanStart = Clock::now();
	return true;
}

bool CLanServerQuery::SendQuery(const uint8_t aAddress[4], uint16_t nPort)
{
	uint8_t aQuery[ServerQuery::kFullQuerySize];
	ServerQuery::BuildFullQuery(m_nKey, aQuery);
	if (!Send(aAddress, nPort, aQuery, sizeof(aQuery)))
		return false;
	Request request;
	std::copy(aAddress, aAddress + 4, request.aAddress);
	request.nPort = nPort;
	request.sent = Clock::now();
	request.bDone = false;
	m_aRequests.push_back(request);
	return true;
}

bool CLanServerQuery::QueryServer(const std::string& sHost, uint16_t nPort)
{
	uint8_t aAddress[4];
	if (inet_pton(AF_INET, sHost.c_str(), aAddress) != 1 || !ServerQuery::IsLanAddress(aAddress))
	{
		AddMessage(sHost + " is not an address of the LAN");
		return false;
	}
	if (!OpenSocket())
		return false;
	if (SendQuery(aAddress, nPort))
		return true;
	Stop();
	return false;
}

std::vector<CLanServerQuery::Server> CLanServerQuery::Poll()
{
	std::vector<Server> aServers;
	if (m_nSocket < 0)
		return aServers;

	uint8_t aData[2048];
	for (int i = 0; i < kMaxPacketsPerPoll; i++)
	{
		sockaddr_in from;
		socklen_t nFromSize = sizeof(from);
		ssize_t nSize = recvfrom(m_nSocket, aData, sizeof(aData), 0, (sockaddr*)&from, &nFromSize);
		if (nSize < 0)
		{
			// A port without a host gives ECONNREFUSED on some systems. The other answers are still in the socket.
			if (errno == ECONNREFUSED || errno == EINTR)
				continue;
			break;
		}
		uint8_t aAddress[4];
		memcpy(aAddress, &from.sin_addr, 4);
		const uint16_t nPort = ntohs(from.sin_port);
		if (!ServerQuery::IsLanAddress(aAddress))
			continue;

		Request* pRequest = FindRequest(aAddress, nPort);
		if (!pRequest)
		{
			if (m_bScan && m_aRequests.size() < kMaxServers && ServerQuery::IsEchoReply(aData, (size_t)nSize, m_nKey))
				SendQuery(aAddress, nPort);
			continue;
		}
		Server server;
		if (pRequest->bDone || !ServerQuery::ParseReply(aData, (size_t)nSize, m_nKey, server.info))
			continue;
		pRequest->bDone = true;
		server.sHost = FormatAddress(aAddress);
		server.nPort = nPort;
		server.nPing = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - pRequest->sent).count();
		aServers.push_back(server);
	}

	const Clock::time_point now = Clock::now();
	if (m_bScan && now - m_ScanStart >= kScanTime)
		m_bScan = false;
	bool bWaiting = m_bScan;
	for (Request& request : m_aRequests)
	{
		if (request.bDone)
			continue;
		if (now - request.sent < kQueryTime)
		{
			bWaiting = true;
			continue;
		}
		request.bDone = true;
		AddMessage(FormatAddress(request.aAddress) + ":" + std::to_string(request.nPort) + " does not send its server info");
	}
	if (!bWaiting)
		Stop();
	return aServers;
}

#else

bool CLanServerQuery::StartScan(uint16_t)
{
	AddMessage("this build has no UDP socket for the server info");
	return false;
}

bool CLanServerQuery::QueryServer(const std::string&, uint16_t)
{
	AddMessage("this build has no UDP socket for the server info");
	return false;
}

void CLanServerQuery::Stop()
{
}

std::vector<CLanServerQuery::Server> CLanServerQuery::Poll()
{
	return std::vector<Server>();
}

#endif
