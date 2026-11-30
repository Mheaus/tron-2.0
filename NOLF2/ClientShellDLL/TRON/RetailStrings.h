#ifndef __RETAIL_STRINGS_H__
#define __RETAIL_STRINGS_H__

#include "ltbasetypes.h"

// Copies the string nId from the retail CRES.DLL string table into pBuf.
// The retail dialogue text is only in that DLL (GameDLL.rez). Returns the length, or 0.
uint32 LoadRetailString(int nId, char* pBuf, uint32 nBufLen);

// Returns the TEXT resource sName of the retail CRES.DLL as a NUL-terminated
// code page 1252 string, or NULL. The credits use it.
const char* LoadRetailText(const char* sName);

#endif
