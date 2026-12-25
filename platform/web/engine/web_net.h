#pragma once

#include <netinet/in.h>

// Datagrams for the UDP driver of the engine. A browser has no UDP, so each datagram is one binary WebSocket
// message to a relay (tools/relay/relay.mjs). The page owns the WebSocket (platform/web/run/browser/net.mjs),
// because it must receive while the engine blocks its Worker: a join waits for the host and a level load takes seconds.

// The first packet to an address opens the WebSocket to it. A packet to another address closes the old WebSocket.
bool web_net_send(const sockaddr_in &to, const void *data, int size);

// Copies the next datagram into data. Returns its size, or 0 if no datagram waits.
int web_net_receive(void *data, int maxSize, sockaddr_in &from);

// Blocks the engine Worker until a datagram comes, for at most timeoutMs.
void web_net_wait(int timeoutMs);

// The relay refused or closed the WebSocket. This stays true until web_net_close.
bool web_net_is_lost();

void web_net_close();
