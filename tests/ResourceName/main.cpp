// The names of files that a server sends to a client.
#include "resourcename.h"
#include <stdio.h>

static int s_nFailed = 0;

static void Check(bool bOk, const char* szWhat, const char* szName)
{
	if (bOk) return;
	printf("FAIL %s: %s\n", szWhat, szName);
	++s_nFailed;
}

int main()
{
	const char* const aGood[] = {
		"props\\skins\\a.dtx", "props/skins/a.dtx", "DEEP/A.B\\C-1/NAME.DTX", "a", "a.b.c", "snd\\\\a.wav", "a b\\c d.ltb",
	};
	for (const char* sz : aGood)
	{
		Check(IsPlainResourceName(sz), "refused", sz);
		Check(SkipRootSeparator(sz) == sz, "changed by the server", sz);
	}

	// The server takes them from a level and sends them without the separator.
	const char* const aRooted[] = { "\\deep\\a.b\\c-1\\name.dtx", "/deep/name.dtx", "\\a.dtx" };
	for (const char* sz : aRooted)
	{
		Check(IsPlainResourceName(SkipRootSeparator(sz)), "refused after the server", sz);
	}

	const char* const aBad[] = {
		"", "\\", "/", "/etc/passwd", "\\etc\\passwd", "\\/etc/passwd", "/\\etc", "\\\\server\\share\\a.dtx", "\\\\?\\C:\\a", "\\\\.\\pipe\\a", "//server/a",
		"C:\\a.dtx", "c:a.dtx", "\\C:\\a.dtx", "a.dtx:stream", "..", "..\\a", "../a", "\\..\\a", "/../a", "a\\..\\..\\b", "a/../../b", "a\\..", "a/b/..",
	};
	for (const char* sz : aBad)
	{
		Check(!IsPlainResourceName(sz), "taken", sz);
	}

	// The server does not make a good name of these.
	const char* const aStillBad[] = { "\\\\server\\share\\a.dtx", "//server/a", "\\C:\\a.dtx", "\\..\\a", "/../a" };
	for (const char* sz : aStillBad)
	{
		Check(!IsPlainResourceName(SkipRootSeparator(sz)), "taken after the server", sz);
	}

	if (!s_nFailed) printf("all ok\n");
	return s_nFailed ? 1 : 0;
}
