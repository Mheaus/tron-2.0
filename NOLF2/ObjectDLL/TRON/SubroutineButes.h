// ----------------------------------------------------------------------- //
//
// MODULE  : SubroutineButes.h
//
// PURPOSE : Server reader of the weapon strings of SUBROUTINES.TXT
//
// ----------------------------------------------------------------------- //

#ifndef __SUBROUTINE_BUTES_H__
#define __SUBROUTINE_BUTES_H__

#include <string>

// The subroutine version that a fire message gives when the weapon has no subroutine.
const uint8 kSubroutineVersionNone = 0xff;

// Reads <Key><Alpha|Beta|Gold>[Corrupt]<Difficulty> of the record of a subroutine.
// Returns an empty string, with a log line, if the value does not exist.
std::string GetSubroutineVersionString( const char *pszSubroutine, const char *pszKey, uint8 nVersion, bool bCorrupt );

#endif // __SUBROUTINE_BUTES_H__
