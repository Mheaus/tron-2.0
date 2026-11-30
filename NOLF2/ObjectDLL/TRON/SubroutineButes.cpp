// ----------------------------------------------------------------------- //
//
// MODULE  : SubroutineButes.cpp
//
// PURPOSE : Server reader of the weapon strings of SUBROUTINES.TXT
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "SubroutineButes.h"
#include "GameButeMgr.h"
#include "GameServerShell.h"
#include <set>

namespace
{
	class CSubroutineButes : public CGameButeMgr
	{
	public:
		virtual LTBOOL Init( const char* szAttributeFile = "" )
		{
			if ( !Parse( szAttributeFile ) )
			{
				g_pLTServer->CPrint( "CSubroutineButes: cannot read %s", szAttributeFile );
				return LTFALSE;
			}
			return LTTRUE;
		}

		std::string FindTag( const char *pszName )
		{
			char szTag[32];
			for ( int i = 0; i < 100; ++i )
			{
				LTSNPrintF( szTag, sizeof( szTag ), "Subroutine%d", i );
				if ( !m_buteMgr.Exist( szTag ) )
				{
					continue;
				}
				char szName[64];
				m_buteMgr.GetString( szTag, "Name", "", szName, sizeof( szName ) );
				if ( !stricmp( szName, pszName ) )
				{
					return szTag;
				}
			}
			return std::string();
		}

		std::string GetString( const char *pszTag, const char *pszKey )
		{
			if ( !m_buteMgr.Exist( pszTag, pszKey ) )
			{
				return std::string();
			}
			char szValue[128];
			m_buteMgr.GetString( pszTag, pszKey, "", szValue, sizeof( szValue ) );
			return szValue;
		}
	};
}

std::string GetSubroutineVersionString( const char *pszSubroutine, const char *pszKey, uint8 nVersion, bool bCorrupt )
{
	static const char *s_aVersion[] = { "Alpha", "Beta", "Gold" };
	static const char *s_aDifficulty[] = { "Easy", "Normal", "Hard", "VeryHard" };
	static CSubroutineButes s_Butes;
	static bool s_bLoaded = false;
	static std::set<std::string> s_LoggedMissing;

	if ( !s_bLoaded )
	{
		s_bLoaded = true;
		s_Butes.Init( "Attributes\\Subroutines.txt" );
	}

	int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
	nDifficulty = LTCLAMP( nDifficulty, 0, 3 );
	char szKey[96];
	LTSNPrintF( szKey, sizeof( szKey ), "%s%s%s%s", pszKey, s_aVersion[ LTMIN( nVersion, (uint8)2 ) ],
		bCorrupt ? "Corrupt" : "", s_aDifficulty[ nDifficulty ] );

	const std::string strTag = s_Butes.FindTag( pszSubroutine );
	const std::string strValue = strTag.empty() ? std::string() : s_Butes.GetString( strTag.c_str(), szKey );
	if ( strValue.empty() && s_LoggedMissing.insert( std::string( pszSubroutine ) + "." + szKey ).second )
	{
		g_pLTServer->CPrint( "CSubroutineButes: no %s in subroutine %s", szKey, pszSubroutine );
	}
	return strValue;
}
