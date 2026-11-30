#ifndef __RETAIL_STRINGS_H__
#define __RETAIL_STRINGS_H__

#include "ltbasetypes.h"

// Copies the string nId from the retail CRES.DLL string table into pBuf.
// The retail dialogue text is only in that DLL (GameDLL.rez). Returns the length, or 0.
uint32 LoadRetailString(int nId, char* pBuf, uint32 nBufLen);

// Copies the retail string nId into pBuf and puts nArg1 and nArg2 at its %1!d! and %2!d! inserts.
// Returns the length, or 0 if the retail string is missing.
uint32 FormatRetailString(int nId, char* pBuf, uint32 nBufLen, int nArg1, int nArg2);

#endif
