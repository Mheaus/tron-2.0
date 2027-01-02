#ifndef __RESOURCENAME_H__
#define __RESOURCENAME_H__

#include <string.h>

// Level data can have names with one separator at the start, "\deep\x.dtx". The archives take them as "deep\x.dtx".
// The server sends that form, because a client refuses every name that starts with a separator.
inline const char* SkipRootSeparator(const char *pName)
{
	return (pName[0] == '\\' || pName[0] == '/') ? pName + 1 : pName;
}

// True for a name that stays in the resource trees. The client asks this for the names of a server.
inline bool IsPlainResourceName(const char *pName)
{
	return pName[0] && pName[0] != '/' && pName[0] != '\\' && !strchr(pName, ':') && !strstr(pName, "..");
}

#endif // __RESOURCENAME_H__
