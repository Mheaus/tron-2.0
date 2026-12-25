// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenTeamSelect.cpp
//
// PURPOSE : Team choice of Disc Arena, Disc Tournament and Light Cycles
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenTeamSelect.h"
#include "RetailStrings.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"
#include "ClientInfoMgr.h"
#include "GameClientShell.h"
#include "DiscArenaClient.h"
#include "LightCycleMPClient.h"
#include "TronClientTeams.h"
#include "MsgIDs.h"
#include "ltguiframe.h"

namespace
{
	// Retail CRES string IDs (CSHELL Build 0x1008b110, OnFocus 0x1008bcd0).
	enum
	{
		kStrPlayers = 386,
		kStrPing = 387,
		kStrWins = 693,
		kStrTeam = 3272,
		kStrMatchesWon = 3273,
		kStrRacesWon = 3264,
		kStrSelectTeam = 3285,
		kStrSpectators = 3286,
		kStrPoints = 3296,
		kStrHelp = 3313,
		kStrJoinSpectators = 3314,
	};

	// Retail CSHELL 0x1008bc30: 0x433..0x442 choose the team of a row, 0x447 the spectators.
	enum
	{
		CMD_FIRST_TEAM_ROW = 0x433,
		CMD_SPECTATORS = 0x447,
	};

	const int kSpectatorTeam = 16;
	const uint8 kTeamChangeSub = 0x51;

	bool IsLightCycles()
	{
		return g_pGameClientShell->GetGameType() == eGameTypeMultiplayerLightcycles;
	}

	uint8 NumTeams()
	{
		return IsLightCycles() ? CLightCycleMPClient::Instance().GetNumTeams() : CDiscArenaClient::Instance().GetNumTeams();
	}

	uint32 TeamRevision()
	{
		return (IsLightCycles() ? CLightCycleMPClient::Instance().GetTeamRevision() : CDiscArenaClient::Instance().GetTeamRevision()) + CTronClientTeams::Instance().GetRevision();
	}

	int TeamOfClient(uint32 nClientId)
	{
		return IsLightCycles() ? CLightCycleMPClient::Instance().GetTeamOfClient(nClientId) : CDiscArenaClient::Instance().GetTeamOfClient(nClientId);
	}

	std::string Number(int n)
	{
		char szText[16];
		LTSNPrintF(szText, sizeof(szText), "%d", n);
		return szText;
	}

	std::string TeamName(int nTeam)
	{
		return IsLightCycles() ? CLightCycleMPClient::Instance().GetTeamName(nTeam) : CDiscArenaClient::Instance().GetTeamName(nTeam);
	}
}

CScreenTeamSelect::CScreenTeamSelect()
{
	m_pTeamHeader = LTNULL;
	m_pSpectatorHeader = LTNULL;
	for (int i = 0; i < kMaxTeamRows; i++)
	{
		m_pTeamRows[i] = LTNULL;
		m_nRowTeam[i] = -1;
	}
	for (int i = 0; i < kMaxSpectatorRows; i++)
		m_pSpectatorRows[i] = LTNULL;
	m_nRevision = 0;
	m_nTextColor = 0;
	m_nPlayerTextColor = 0;
}

std::string CScreenTeamSelect::RetailText(int nId) const
{
	char szText[256];
	if (!LoadRetailString(nId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("TeamSelect: retail string %d is missing.", nId);
		return std::string(" ");
	}
	return szText;
}

uint32 CScreenTeamSelect::LayoutColor(const char* szColor, const char* szAlpha) const
{
	LTVector vColor = g_pLayoutMgr->GetScreenCustomVector((eScreenID)m_nScreenID, szColor);
	float fAlpha = szAlpha ? g_pLayoutMgr->GetScreenCustomFloat((eScreenID)m_nScreenID, szAlpha) : 1.0f;
	return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
}

CLTGUIColumnCtrl* CScreenTeamSelect::AddRow(uint32 dwCommand, int nHelpId, LTIntPt pos, uint8 nFontSize, uint32 nColor)
{
	CLTGUIColumnCtrl* pRow = AddColumnCtrl(dwCommand, nHelpId, pos, dwCommand == 0);
	pRow->SetFont(LTNULL, nFontSize);
	pRow->SetColors(m_SelectedColor, nColor, nColor);
	return pRow;
}

// Retail Build 0x1008b110: two frames, the team list with five columns and the spectator list with two.
// Each team row has command 0x433 + row and help 3313. Each of the 16 spectator rows, empty or not, has
// command 0x447 and help 3314.
LTBOOL CScreenTeamSelect::Build()
{
	CreateTitle(RetailText(kStrSelectTeam).c_str());
	if (!CBaseScreen::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;
	m_nTextColor = LayoutColor("TextColor", LTNULL);
	m_nPlayerTextColor = LayoutColor("PlayerTextColor", LTNULL);
	const uint32 nFrameColor = LayoutColor("FrameColor", "FrameAlpha");
	const uint8 nHeaderSize = (uint8)g_pLayoutMgr->GetScreenCustomInt(eId, "HeaderFontSize");
	const uint8 nListSize = (uint8)g_pLayoutMgr->GetScreenCustomInt(eId, "ListFontSize");
	const LTRect rcTeams = g_pLayoutMgr->GetScreenCustomRect(eId, "TeamRect");
	const LTRect rcSpectators = g_pLayoutMgr->GetScreenCustomRect(eId, "SpectatorRect");

	const LTRect* aRects[2] = { &rcTeams, &rcSpectators };
	for (int i = 0; i < 2; i++)
	{
		CLTGUIFrame* pFrame = debug_new(CLTGUIFrame);
		pFrame->Create(nFrameColor, (uint16)(aRects[i]->right - aRects[i]->left), (uint16)(aRects[i]->bottom - aRects[i]->top));
		pFrame->SetBasePos(LTIntPt(aRects[i]->left, aRects[i]->top));
		pFrame->Enable(LTFALSE);
		AddControl(pFrame);
	}

	LTIntPt pos(rcTeams.left + 4, rcTeams.top + 4);
	m_pTeamHeader = AddRow(LTNULL, LTNULL, pos, nHeaderSize, m_nTextColor);
	m_pTeamHeader->AddColumn(RetailText(kStrTeam).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "TeamColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(" ", (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "MatchesWonColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(RetailText(kStrPlayers).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "PlayerColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(" ", (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "GamesWonColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(RetailText(kStrPing).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "PingColumn"), LTTRUE);
	m_pTeamHeader->Enable(LTFALSE);
	pos.y += nHeaderSize + 4;
	m_TeamListPos = pos;
	for (int i = 0; i < kMaxTeamRows; i++)
	{
		m_pTeamRows[i] = AddRow(CMD_FIRST_TEAM_ROW + i, kStrHelp, pos, nListSize, m_nTextColor);
		for (int c = 0; c < m_pTeamHeader->GetNumColumns(); c++)
			m_pTeamRows[i]->AddColumn(" ", m_pTeamHeader->GetColumn((uint8)c)->GetFixedWidth(), LTTRUE);
		m_pTeamRows[i]->Show(LTFALSE);
		pos.y += nListSize + 2;
	}

	pos = LTIntPt(rcSpectators.left + 4, rcSpectators.top + 4);
	m_pSpectatorHeader = AddRow(LTNULL, LTNULL, pos, nHeaderSize, m_nTextColor);
	m_pSpectatorHeader->AddColumn(RetailText(kStrSpectators).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "SpectatorColumn"), LTTRUE);
	m_pSpectatorHeader->AddColumn(RetailText(kStrPing).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "SpectatorPingColumn"), LTTRUE);
	m_pSpectatorHeader->Enable(LTFALSE);
	pos.y += nHeaderSize + 4;
	for (int i = 0; i < kMaxSpectatorRows; i++)
	{
		m_pSpectatorRows[i] = AddRow(CMD_SPECTATORS, kStrJoinSpectators, pos, nListSize, m_nTextColor);
		m_pSpectatorRows[i]->AddColumn(" ", m_pSpectatorHeader->GetColumn(0)->GetFixedWidth(), LTTRUE);
		m_pSpectatorRows[i]->AddColumn(" ", m_pSpectatorHeader->GetColumn(1)->GetFixedWidth(), LTTRUE);
		pos.y += nListSize + 2;
	}

	UseBack(LTTRUE, LTTRUE);
	return LTTRUE;
}

// Retail OnFocus 0x1008bcd0: Light Cycles shows points and races won, the arena games matches won and wins.
void CScreenTeamSelect::SetHeaders()
{
	m_pTeamHeader->SetString(1, RetailText(IsLightCycles() ? kStrPoints : kStrMatchesWon).c_str());
	m_pTeamHeader->SetString(3, RetailText(IsLightCycles() ? kStrRacesWon : kStrWins).c_str());
}

// Retail 0x1008bf00: each team has one row for each place in the team, free or not. All its rows choose the team.
void CScreenTeamSelect::Refresh()
{
	m_nRevision = TeamRevision();
	const int nTeams = LTMIN((int)NumTeams(), (int)kSpectatorTeam);
	if (!nTeams)
		g_pLTClient->CPrint("TeamSelect: the server sent no team table.");

	std::vector<CLIENT_INFO*> aMembers[kSpectatorTeam];
	int nSpectators = 0;
	uint32 nLocalId = 0;
	g_pLTClient->GetLocalClientID(&nLocalId);
	for (CLIENT_INFO* pInfo = g_pInterfaceMgr->GetClientInfoMgr()->GetFirstClient(); pInfo; pInfo = pInfo->pNext)
	{
		const int nTeam = TeamOfClient(pInfo->nID);
		if (nTeam >= 0 && nTeam < nTeams)
		{
			aMembers[nTeam].push_back(pInfo);
		}
		else if (nSpectators < kMaxSpectatorRows)
		{
			m_pSpectatorRows[nSpectators]->SetString(0, pInfo->sName.c_str());
			m_pSpectatorRows[nSpectators]->SetString(1, Number(pInfo->nPing).c_str());
			m_pSpectatorRows[nSpectators]->SetColors(m_nPlayerTextColor, pInfo->nID == nLocalId ? m_nPlayerTextColor : m_nTextColor, m_nTextColor);
			nSpectators++;
		}
	}
	for (int i = nSpectators; i < kMaxSpectatorRows; i++)
	{
		m_pSpectatorRows[i]->SetString(0, " ");
		m_pSpectatorRows[i]->SetString(1, " ");
	}

	const int nListSize = g_pLayoutMgr->GetScreenCustomInt((eScreenID)m_nScreenID, "ListFontSize");
	LTIntPt pos = m_TeamListPos;
	int nRow = 0;
	for (int t = 0; t < nTeams; t++)
	{
		const TronTeamRecord& team = CTronClientTeams::Instance().GetTeam(t);
		const int nPlaces = LTMAX(LTMAX((int)team.nMaxMembers, 1), (int)aMembers[t].size());
		for (int i = 0; i < nPlaces && nRow < kMaxTeamRows; i++)
		{
			CLTGUIColumnCtrl* pRow = m_pTeamRows[nRow];
			m_nRowTeam[nRow++] = t;
			pRow->SetBasePos(pos);
			pRow->ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());
			pos.y += nListSize + 2;

			// Retail 0x1008c6e4: Light Cycles show the points (+0x12), the other types the match wins (+0x0c).
			pRow->SetString(0, i > 0 ? " " : (nPlaces > 1 ? TeamName(t).c_str() : "  -"));
			pRow->SetString(1, i > 0 ? " " : Number(IsLightCycles() ? team.nPoints : team.nScore).c_str());
			CLIENT_INFO* pInfo = i < (int)aMembers[t].size() ? aMembers[t][i] : LTNULL;
			pRow->SetString(2, pInfo ? pInfo->sName.c_str() : "-");
			// Retail 0x1008c8e4: the game wins of the player, or in game type 7 the races won.
			const int nWins = !pInfo ? 0 : (IsLightCycles() ? (int)CTronClientTeams::Instance().GetCycleRecord(pInfo->nID).nRaceWins : (int)pInfo->nGameWins);
			pRow->SetString(3, pInfo ? Number(nWins).c_str() : "-");
			pRow->SetString(4, pInfo ? Number(pInfo->nPing).c_str() : "-");
			const uint32 nColor = (pInfo && pInfo->nID == nLocalId) ? m_nPlayerTextColor : m_nTextColor;
			pRow->SetColors(m_SelectedColor, nColor, nColor);
			pRow->Show(LTTRUE);
		}
		// Retail 0x1008c470: a gap of one line before the next team.
		if (nPlaces > 1)
			pos.y += nListSize;
	}
	for (; nRow < kMaxTeamRows; nRow++)
	{
		m_pTeamRows[nRow]->Show(LTFALSE);
		m_nRowTeam[nRow] = -1;
	}
}

void CScreenTeamSelect::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char* buffer, int bufLen)
{
	if ((dwHelpId == kStrHelp || dwHelpId == kStrJoinSpectators) && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

void CScreenTeamSelect::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		SetHeaders();
		Refresh();
	}
	CBaseScreen::OnFocus(bFocus);
}

// Retail slot 6 (0x1008bed0) rebuilds the lists when the team table changes.
LTBOOL CScreenTeamSelect::Render(HSURFACE hDestSurf)
{
	if (m_nRevision != TeamRevision())
		Refresh();
	return CBaseScreen::Render(hDestSurf);
}

int CScreenTeamSelect::GetTeamOfCommand(uint32 dwCommand) const
{
	if (dwCommand == CMD_SPECTATORS)
		return kSpectatorTeam;
	if (dwCommand >= CMD_FIRST_TEAM_ROW && dwCommand < CMD_FIRST_TEAM_ROW + kMaxTeamRows)
		return m_nRowTeam[dwCommand - CMD_FIRST_TEAM_ROW];
	return -1;
}

// Retail 0x100f1d50: message 200, sub id 0x51, the local client id and the team.
void CScreenTeamSelect::SendTeam(int nTeam)
{
	uint32 nLocalId = 0;
	g_pLTClient->GetLocalClientID(&nLocalId);
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DISC_ARENA);
	cMsg.Writeuint8(kTeamChangeSub);
	cMsg.Writeuint32(nLocalId);
	cMsg.Writeuint8((uint8)nTeam);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	g_pLTClient->CPrint("TeamSelect: client %u asks for team %d.", nLocalId, nTeam);
}

// Retail 0x1008bc30. The screen stays open after a choice.
uint32 CScreenTeamSelect::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	const int nTeam = GetTeamOfCommand(dwCommand);
	if (nTeam >= 0)
	{
		SendTeam(nTeam);
		return 1;
	}
	return CBaseScreen::OnCommand(dwCommand, dwParam1, dwParam2);
}
