#include "web_net.h"

#include <arpa/inet.h>
#include <emscripten.h>
#include <netdb.h>

#include <cstdio>

EM_JS(void, web_net_js_open, (const char *host, int port), {
	if (Module.webNet) Module.webNet.open(UTF8ToString(host), port);
});

EM_JS(void, web_net_js_send, (const void *data, int size), {
	if (Module.webNet) Module.webNet.send(HEAPU8.slice(data, data + size));
});

EM_JS(int, web_net_js_receive, (void *data, int maxSize), {
	return Module.webNet ? Module.webNet.receive(HEAPU8, data, maxSize) : 0;
});

EM_JS(void, web_net_js_wait, (int timeoutMs), {
	if (Module.webNet) Module.webNet.wait(timeoutMs);
});

EM_JS(int, web_net_js_is_lost, (), {
	return !Module.webNet || Module.webNet.isLost() ? 1 : 0;
});

EM_JS(void, web_net_js_close, (), {
	if (Module.webNet) Module.webNet.close();
});

namespace {

bool g_open = false;
sockaddr_in g_relay = {};

bool SameAddress(const sockaddr_in &a, const sockaddr_in &b)
{
	return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

}

bool web_net_send(const sockaddr_in &to, const void *data, int size)
{
	if (!g_open || !SameAddress(to, g_relay))
	{
		web_net_close();
		// gethostbyname gives a made-up address for a host name. getnameinfo gives the name back.
		char host[NI_MAXHOST];
		if (getnameinfo((const sockaddr *)&to, sizeof(to), host, sizeof(host), nullptr, 0, 0) != 0)
		{
			printf("web net: no host name for the relay address\n");
			return false;
		}
		g_relay = to;
		g_open = true;
		web_net_js_open(host, ntohs(to.sin_port));
	}
	if (web_net_js_is_lost())
		return false;
	web_net_js_send(data, size);
	return true;
}

int web_net_receive(void *data, int maxSize, sockaddr_in &from)
{
	if (!g_open)
		return 0;
	from = g_relay;
	return web_net_js_receive(data, maxSize);
}

void web_net_wait(int timeoutMs)
{
	web_net_js_wait(timeoutMs);
}

bool web_net_is_lost()
{
	return g_open && web_net_js_is_lost();
}

void web_net_close()
{
	if (!g_open)
		return;
	g_open = false;
	web_net_js_close();
}
