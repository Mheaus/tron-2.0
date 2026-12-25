// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenMulti.cpp
//
// PURPOSE : Interface screen for hosting and joining multi player games
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenMulti.h"
#include "BaseScreenJoin.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "GameClientShell.h"
#include "ClientSaveLoadMgr.h"
#include "RetailStrings.h"
#ifdef __EMSCRIPTEN__
#include "ClientMultiplayerMgr.h"
#include "InterfaceMgr.h"
#include "MissionMgr.h"
#endif

namespace
{
	// Retail CRES string IDs of the multiplayer menu.
	enum
	{
		kStrTitle = 23,
		kStrPlayerSetup = 224,
		kStrJoinInternet = 225,
		kStrHost = 226,
		kStrHelpPlayerSetup = 227,
		kStrHelpJoinInternet = 228,
		kStrHelpHost = 229,
		kStrJoinLAN = 599,
		kStrHelpJoinLAN = 606,
	};

	std::string RetailText(int nId)
	{
		char szText[256];
		if (!LoadRetailString(nId, szText, sizeof(szText)))
		{
			g_pLTClient->CPrint("ScreenMulti: retail string %d is missing.", nId);
			return std::string();
		}
		return szText;
	}

#ifdef __EMSCRIPTEN__
	// A browser has no UDP: it cannot host a game or search for servers. It joins through a relay (docs/browser.md).
	std::string s_sRelayAddress = "127.0.0.1";

	void JoinRelayCallBack(LTBOOL bReturn, void *pData)
	{
		const char* pszAddress = (const char*)pData;
		if (!bReturn || !pszAddress || !pszAddress[0])
			return;
		s_sRelayAddress = pszAddress;
		g_pLTClient->CPrint("ScreenMulti: join through the relay %s.", s_sRelayAddress.c_str());
		if (!g_pClientMultiplayerMgr->SetupClient(s_sRelayAddress.c_str(), "", "") || !g_pMissionMgr->StartGameAsClient())
			g_pInterfaceMgr->LoadFailed();
	}

	void AskRelayAddress()
	{
		MBCreate mb;
		mb.eType = LTMB_EDIT;
		mb.pFn = JoinRelayCallBack;
		mb.pString = s_sRelayAddress.c_str();
		mb.nMaxChars = 60;
		g_pInterfaceMgr->ShowMessageBox("Address of the relay to the game (host or host:port)", &mb);
	}

	void RefuseToHost()
	{
		MBCreate mb;
		g_pInterfaceMgr->ShowMessageBox("The browser version cannot host a game. Host with the macOS or Linux version, then join here through a relay.", &mb);
	}
#endif
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenMulti::CScreenMulti()
{
}

CScreenMulti::~CScreenMulti()
{

}

// Build the screen
LTBOOL CScreenMulti::Build()
{

	CreateTitle(RetailText(kStrTitle).c_str());

	// Retail order: Player setup, Join Internet game, Join LAN game, Host.
	AddTextItem(RetailText(kStrPlayerSetup).c_str(), CMD_PLAYER, kStrHelpPlayerSetup);
	AddTextItem(RetailText(kStrJoinInternet).c_str(), CMD_JOIN, kStrHelpJoinInternet);
	AddTextItem(RetailText(kStrJoinLAN).c_str(), CMD_JOIN_LAN, kStrHelpJoinLAN);
	AddTextItem(RetailText(kStrHost).c_str(), CMD_HOST, kStrHelpHost);

 	// Make sure to call the base class
	return CBaseScreen::Build();
}

uint32 CScreenMulti::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch(dwCommand)
	{
	case CMD_PLAYER:
		{
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_PLAYER);
			break;
		}
	case CMD_JOIN:
	case CMD_JOIN_LAN:
		{
#ifdef __EMSCRIPTEN__
			AskRelayAddress();
			break;
#endif
			// Retail opens one server list screen with an Internet or LAN flag.
			CBaseScreenJoin::SetInternet(dwCommand == CMD_JOIN);
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_JOIN_SERVER_LIST);
			break;
		}
	case CMD_HOST:
		{
#ifdef __EMSCRIPTEN__
			RefuseToHost();
			break;
#endif
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_HOST_CONNECTION);
			break;
		}
	default:
		return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
	}
	return 1;
};


void CScreenMulti::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	bool bRetailHelp = (dwHelpId == kStrHelpPlayerSetup || dwHelpId == kStrHelpJoinInternet ||
		dwHelpId == kStrHelpJoinLAN || dwHelpId == kStrHelpHost);
	if (bRetailHelp && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

// Change in focus
void    CScreenMulti::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		// Switch save/load to use mp folders.  If we go back to the
		// mainscreen, it will switch back to sp folders.
		g_pClientSaveLoadMgr->SetUseMultiplayerFolders( true );

        UpdateData(LTFALSE);
	}
	else
	{
		UpdateData();
	}
	CBaseScreen::OnFocus(bFocus);
}

