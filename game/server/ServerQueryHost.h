// ----------------------------------------------------------------------- //
//
// MODULE  : ServerQueryHost.h
//
// PURPOSE : The host of a multiplayer game answers the server list queries of the LAN
//           (retail OBJECT.LTO 0x1005e210..0x1005e920)
//
// ----------------------------------------------------------------------- //

#ifndef __SERVER_QUERY_HOST_H__
#define __SERVER_QUERY_HOST_H__

namespace ServerQueryHost
{
	// Reads a packet that comes from no connection. Returns true if the packet is a server query.
	bool	OnPacket(ILTMessage_Read* pMsg, const uint8 aAddress[4], uint16 nPort);
}

#endif // __SERVER_QUERY_HOST_H__
