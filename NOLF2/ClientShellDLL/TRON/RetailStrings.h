#ifndef __RETAIL_STRINGS_H__
#define __RETAIL_STRINGS_H__

#include "ltbasetypes.h"

// Copies the string nId from the retail CRES.DLL string table into pBuf.
// The retail dialogue text is only in that DLL (GameDLL.rez). Returns the length, or 0.
uint32 LoadRetailString(int nId, char* pBuf, uint32 nBufLen);

#endif
