#include "Stdafx.h"
#include "TestBot.h"
#include "InterfaceMgr.h"
#include "ScreenMgr.h"
#include "BaseScreen.h"
#include "BaseScreenJoin.h"
#include "HUDMgr.h"
#include "HUDChatInput.h"
#include "TronHUDMgr.h"
#include "CommandIDs.h"
#include "ltguitextitemctrl.h"
#include "ltguicolumnctrl.h"
#include "ltguicyclectrl.h"
#include "ltguilistctrl.h"
#include "ltguieditctrl.h"
#include "ltguislider.h"
#include "VKDefs.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

// The menu verbs of the test bot drive the screens with the mouse and key entry points of the interface,
// as a player does: a click goes through the hit test of the screen, a key through the focus of the screen.
namespace
{
	struct ChatLine
	{
		std::string	sText;
		int			nType;
	};
	std::vector<ChatLine> s_ChatLines;

	std::string Format(const char* szFormat, ...)
	{
		char szBuf[2048];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		return szBuf;
	}

	std::string LowerText(const std::string& s)
	{
		std::string sOut = s;
		for (size_t i = 0; i < sOut.size(); i++) sOut[i] = (char)tolower((unsigned char)sOut[i]);
		return sOut;
	}

	std::string PolyText(CUIPolyString* pString)
	{
		return (pString && pString->GetText()) ? pString->GetText() : "";
	}

	// The texts of a control: its caption, its columns, the choices of a cycle, the text of an edit box.
	std::string ControlText(CLTGUICtrl* pCtrl)
	{
		if (CLTGUITextCtrl* pText = dynamic_cast<CLTGUITextCtrl*>(pCtrl))
			return PolyText(pText->GetString());
		if (CLTGUIColumnCtrl* pColumns = dynamic_cast<CLTGUIColumnCtrl*>(pCtrl))
		{
			std::string sText;
			for (uint8 i = 0; i < pColumns->GetNumColumns(); i++)
			{
				const char* szColumn = pColumns->GetString(i);
				if (!szColumn || !szColumn[0]) continue;
				if (!sText.empty()) sText += " | ";
				sText += szColumn;
			}
			return sText;
		}
		if (CLTGUICycleCtrl* pCycle = dynamic_cast<CLTGUICycleCtrl*>(pCtrl))
		{
			std::string sValue = pCycle->GetNumStrings() ? PolyText(pCycle->GetString(pCycle->GetSelIndex())) : "";
			std::string sLabel = PolyText(pCycle->GetHeaderString());
			return sLabel.empty() ? sValue : sLabel + " | " + sValue;
		}
		if (CLTGUISlider* pSlider = dynamic_cast<CLTGUISlider*>(pCtrl))
			return PolyText(pSlider->GetHeaderString()) + " | " + std::to_string(pSlider->GetSliderPos());
		if (CLTGUIEditCtrl* pEdit = dynamic_cast<CLTGUIEditCtrl*>(pCtrl))
			return pEdit->GetText() ? pEdit->GetText() : "";
		return "";
	}

	// The rest of the command line without a "timeout <s>" at its end.
	std::string TextArgument(const std::string& sRest)
	{
		size_t nAt = sRest.rfind(" timeout ");
		if (nAt != std::string::npos && sRest.find_first_not_of("0123456789.", nAt + 9) == std::string::npos)
			return sRest.substr(0, nAt);
		return sRest;
	}

	struct FoundCtrl
	{
		CLTGUICtrl*	pCtrl;
		std::string	sText;
		bool		bInList;
	};

	void CollectControls(CLTGUICtrl* pCtrl, bool bInList, std::vector<FoundCtrl>& aOut)
	{
		if (!pCtrl || !pCtrl->IsVisible()) return;
		if (CLTGUIListCtrl* pList = dynamic_cast<CLTGUIListCtrl*>(pCtrl))
		{
			for (uint16 i = 0; i < pList->GetNumControls(); i++)
				CollectControls(pList->GetControl(i), true, aOut);
			return;
		}
		FoundCtrl found = { pCtrl, ControlText(pCtrl), bInList };
		aOut.push_back(found);
	}

	CBaseScreen* CurrentScreen()
	{
		if (g_pInterfaceMgr->GetGameState() != GS_SCREEN) return LTNULL;
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		return pMgr->GetScreenFromID((eScreenID)pMgr->GetCurrentScreenID());
	}

	std::vector<FoundCtrl> ScreenControls(CBaseScreen* pScreen)
	{
		std::vector<FoundCtrl> aOut;
		for (uint16 i = 0; pScreen; i++)
		{
			CLTGUICtrl* pCtrl = pScreen->GetControl(i);
			if (!pCtrl) break;
			CollectControls(pCtrl, false, aOut);
		}
		return aOut;
	}

	std::string ScreenName()
	{
		if (g_pInterfaceMgr->GetGameState() != GS_SCREEN) return "(no screen)";
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		const char* szName = pMgr->GetScreenName((eScreenID)pMgr->GetCurrentScreenID());
		return szName ? szName : "?";
	}

	void Click(int x, int y)
	{
		g_pInterfaceMgr->OnMouseMove(x, y);
		g_pInterfaceMgr->OnLButtonDown(x, y);
		g_pInterfaceMgr->OnLButtonUp(x, y);
	}

	bool ParseKey(const std::string& sKey, int& nKey)
	{
		static const struct { const char* szName; int nKey; } s_aKeys[] =
		{
			{ "enter", VK_RETURN }, { "escape", VK_ESCAPE }, { "backspace", VK_BACK },
			{ "left", SDLK_LEFT }, { "right", SDLK_RIGHT }, { "up", SDLK_UP }, { "down", SDLK_DOWN },
		};
		for (size_t i = 0; i < sizeof(s_aKeys) / sizeof(s_aKeys[0]); i++)
		{
			if (sKey == s_aKeys[i].szName)
			{
				nKey = s_aKeys[i].nKey;
				return true;
			}
		}
		return false;
	}
}

void TestBotNoteChat(const char* szText, int nType)
{
	if (!CTestBot::IsEnabled() || !szText) return;
	ChatLine line = { szText, nType };
	s_ChatLines.push_back(line);
	g_pLTClient->CPrint("LTBOT chat %d %s", nType, szText);
}

CTestBot::Status CTestBot::UpdateMenuCommand(Command& cmd, std::string& sResult)
{
	const std::string& v = cmd.sVerb;
	const std::vector<std::string>& a = cmd.aArgs;
	const std::string sText = TextArgument(cmd.sRest);

	if (v == "items")
	{
		// items: the screen and the text, command and place of each visible control, for the layout proofs.
		CBaseScreen* pScreen = CurrentScreen();
		if (!pScreen)
		{
			sResult = "no screen";
			return kFail;
		}
		std::vector<FoundCtrl> aCtrls = ScreenControls(pScreen);
		sResult = ScreenName();
		for (size_t i = 0; i < aCtrls.size(); i++)
		{
			CLTGUICtrl* pCtrl = aCtrls[i].pCtrl;
			char szLine[512];
			snprintf(szLine, sizeof(szLine), "; [%s%s] cmd 0x%x at %d,%d size %dx%d%s", aCtrls[i].sText.c_str(),
				aCtrls[i].bInList ? " (list)" : "", pCtrl->GetCommandID(), pCtrl->GetPos().x, pCtrl->GetPos().y,
				pCtrl->GetWidth(), pCtrl->GetHeight(), pCtrl->IsEnabled() ? "" : " disabled");
			sResult += szLine;
		}
		return kOk;
	}

	if (v == "click")
	{
		// click <text> | click cmd <id>: a mouse click at the centre of the first enabled control that matches.
		if (a.empty())
		{
			sResult = "click needs a text or cmd <id>";
			return kFail;
		}
		if (cmd.nStage == 1)
		{
			if (Now() - cmd.fStageTime < 0.3f) return kRunning;
			sResult = cmd.sValue + ", now on " + ScreenName();
			return kOk;
		}
		CBaseScreen* pScreen = CurrentScreen();
		if (!pScreen) return kRunning;
		const bool bByCommand = LowerText(a[0]) == "cmd" && a.size() >= 2;
		const uint32 nCommand = bByCommand ? (uint32)strtoul(a[1].c_str(), LTNULL, 0) : 0;
		const std::string sWanted = LowerText(sText);
		std::vector<FoundCtrl> aCtrls = ScreenControls(pScreen);
		for (size_t i = 0; i < aCtrls.size(); i++)
		{
			CLTGUICtrl* pCtrl = aCtrls[i].pCtrl;
			if (!pCtrl->IsEnabled()) continue;
			bool bMatch = bByCommand ? pCtrl->GetCommandID() == nCommand :
				(!aCtrls[i].sText.empty() && LowerText(aCtrls[i].sText).find(sWanted) != std::string::npos);
			if (!bMatch) continue;
			int x = pCtrl->GetPos().x + LTMAX(pCtrl->GetWidth() / 2, 1);
			int y = pCtrl->GetPos().y + LTMAX(pCtrl->GetHeight() / 2, 1);
			cmd.sValue = Format("clicked [%s] cmd 0x%x at %d,%d on %s", aCtrls[i].sText.c_str(), pCtrl->GetCommandID(), x, y, ScreenName().c_str());
			Click(x, y);
			cmd.nStage = 1;
			cmd.fStageTime = Now();
			return kRunning;
		}
		if (Now() - cmd.fStart < 3.0f) return kRunning;
		sResult = "no enabled control matches on " + ScreenName();
		return kFail;
	}

	if (v == "key")
	{
		// key <name> [count]: key presses to the interface (screen, message box or chat input).
		int nKey = 0;
		if (a.empty() || !ParseKey(LowerText(a[0]), nKey))
		{
			sResult = "key needs enter, escape, backspace, left, right, up or down";
			return kFail;
		}
		int nCount = a.size() >= 2 ? LTMAX(atoi(a[1].c_str()), 1) : 1;
		for (int i = 0; i < nCount; i++)
			g_pInterfaceMgr->OnKeyDown(nKey, 0);
		sResult = Format("%s x%d, now on %s", a[0].c_str(), nCount, ScreenName().c_str());
		return kOk;
	}

	if (v == "slide")
	{
		// slide <text> left|right [count]: select the first enabled control that matches, then send the arrow keys to the screen.
		if (a.size() < 2)
		{
			sResult = "slide needs a text and left or right";
			return kFail;
		}
		int nCount = 1;
		std::string sDir = LowerText(a.back());
		size_t nWords = a.size() - 1;
		if (atoi(a.back().c_str()) > 0 && a.size() >= 3)
		{
			nCount = atoi(a.back().c_str());
			sDir = LowerText(a[a.size() - 2]);
			nWords = a.size() - 2;
		}
		int nKey = 0;
		if ((sDir != "left" && sDir != "right") || !ParseKey(sDir, nKey))
		{
			sResult = "slide needs left or right";
			return kFail;
		}
		std::string sWanted;
		for (size_t w = 0; w < nWords; w++)
			sWanted += (w ? " " : "") + LowerText(a[w]);
		CBaseScreen* pScreen = CurrentScreen();
		if (!pScreen) return kRunning;
		std::vector<FoundCtrl> aCtrls = ScreenControls(pScreen);
		for (size_t i = 0; i < aCtrls.size(); i++)
		{
			CLTGUICtrl* pCtrl = aCtrls[i].pCtrl;
			if (!pCtrl->IsEnabled() || LowerText(aCtrls[i].sText).find(sWanted) != 0) continue;
			pScreen->SetSelection(pScreen->GetIndex(pCtrl));
			for (int k = 0; k < nCount; k++)
				g_pInterfaceMgr->OnKeyDown(nKey, 0);
			std::vector<FoundCtrl> aAfter = ScreenControls(pScreen);
			std::string sNow;
			for (size_t j = 0; j < aAfter.size(); j++)
				if (aAfter[j].pCtrl == pCtrl) sNow = aAfter[j].sText;
			sResult = Format("[%s] %s x%d -> [%s]", aCtrls[i].sText.c_str(), sDir.c_str(), nCount, sNow.c_str());
			return kOk;
		}
		if (Now() - cmd.fStart < 3.0f) return kRunning;
		sResult = "no enabled control starts with " + sWanted + " on " + ScreenName();
		return kFail;
	}

	if (v == "type")
	{
		// type <text>: characters to the interface, as the keyboard sends them.
		for (size_t i = 0; i < sText.size(); i++)
			g_pInterfaceMgr->OnChar((unsigned char)sText[i]);
		sResult = Format("typed %d characters", (int)sText.size());
		return kOk;
	}

	if (v == "servers")
	{
		// servers: the server list of the join screens.
		const std::vector<JoinServer>& aServers = CBaseScreenJoin::GetServers();
		sResult = Format("%d server(s)", (int)aServers.size());
		for (size_t i = 0; i < aServers.size(); i++)
		{
			const JoinServer& s = aServers[i];
			sResult += Format("; %s at %s, %u/%u, type %d, map %s, ping %u%s", s.sName.c_str(), s.GetAddress().c_str(),
				s.nPlayers, s.nMaxPlayers, s.nGameType, s.sMap.c_str(), s.nPing, s.bPassword ? ", password" : "");
		}
		const JoinServer* pSelected = CBaseScreenJoin::GetSelectedServer();
		if (pSelected) sResult += "; selected " + pSelected->GetAddress();
		return kOk;
	}

	if (v == "say" || v == "teamsay")
	{
		// say <text>, teamsay <text>: the chat key, the text and Enter, as a player types them.
		if (!IsPlaying()) return kRunning;
		g_pInterfaceMgr->OnCommandOn(v == "say" ? COMMAND_ID_MESSAGE : COMMAND_ID_TEAM_MESSAGE);
		if (!g_pChatInput->IsVisible())
		{
			sResult = "the chat input does not open";
			return kFail;
		}
		for (size_t i = 0; i < sText.size(); i++)
			g_pInterfaceMgr->OnChar((unsigned char)sText[i]);
		g_pInterfaceMgr->OnKeyDown(VK_RETURN, 0);
		sResult = "sent: " + sText;
		return kOk;
	}

	if (v == "board")
	{
		// board [on|off]: press or release the score key (COMMAND_ID_MISSION), then return the text of the board.
		if (!a.empty() && LowerText(a[0]) == "on")
			g_pInterfaceMgr->OnCommandOn(COMMAND_ID_MISSION);
		else if (!a.empty() && LowerText(a[0]) == "off")
			g_pInterfaceMgr->OnCommandOff(COMMAND_ID_MISSION);
		CTronHUDMgr* pHUD = dynamic_cast<CTronHUDMgr*>(g_pHUDMgr);
		if (!pHUD)
		{
			sResult = "no Tron HUD";
			return kFail;
		}
		pHUD->GetDerezScores()->Update();
		sResult = std::string(pHUD->GetDerezScores()->IsShown() ? "shown: " : "hidden: ") + pHUD->GetDerezScores()->GetText();
		return kOk;
	}

	if (v == "matches")
	{
		// matches [on|off]: hold the match list open or let the ToggleMatches key drive it, then return its text and the status line.
		CTronHUDMgr* pHUD = dynamic_cast<CTronHUDMgr*>(g_pHUDMgr);
		if (!pHUD)
		{
			sResult = "no Tron HUD";
			return kFail;
		}
		if (!a.empty())
			pHUD->GetDiscMatches()->SetForced(LowerText(a[0]) == "on");
		pHUD->GetDiscMatches()->Update();
		pHUD->GetSingleString()->Update();
		sResult = std::string(pHUD->GetDiscMatches()->IsShown() ? "shown: " : "hidden: ") + pHUD->GetDiscMatches()->GetText();
		sResult += "; status line: " + Format("%d ", pHUD->GetSingleString()->GetStringId()) + pHUD->GetSingleString()->GetText();
		return kOk;
	}

	if (v == "chat")
	{
		// chat [text]: the chat lines that the HUD got; with a text, wait for a line that contains it.
		if (a.empty())
		{
			sResult = Format("%d line(s)", (int)s_ChatLines.size());
			for (size_t i = 0; i < s_ChatLines.size(); i++)
				sResult += Format("; [%d] %s", s_ChatLines[i].nType, s_ChatLines[i].sText.c_str());
			return kOk;
		}
		const std::string sWanted = LowerText(sText);
		for (size_t i = 0; i < s_ChatLines.size(); i++)
		{
			if (LowerText(s_ChatLines[i].sText).find(sWanted) != std::string::npos)
			{
				sResult = Format("[%d] %s", s_ChatLines[i].nType, s_ChatLines[i].sText.c_str());
				return kOk;
			}
		}
		return kRunning;
	}

	sResult = "not a menu verb";
	return kFail;
}
