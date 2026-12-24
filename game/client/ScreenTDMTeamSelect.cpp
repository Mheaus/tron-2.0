// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenTDMTeamSelect.cpp
//
// PURPOSE : Team choice of Team Derez
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenTDMTeamSelect.h"
#include "RetailStrings.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"
#include "ClientInfoMgr.h"
#include "GameClientShell.h"
#include "TronClientTeams.h"
#include "MsgIDs.h"
#include "ltguiframe.h"

namespace
{
	// Retail CRES string IDs (OnFocus 0x10089e60, and the [TeamSelect] screen of the port).
	enum
	{
		kStrPlayers = 386,
		kStrPing = 387,
		kStrDerezzes = 3263,
		kStrTeam = 3272,
		kStrSelectTeam = 3285,
		kStrSpectators = 3286,
		kStrHelp = 3313,
		kStrJoinSpectators = 3314,
		kStrRoundsWon = 3715,
	};

	// Retail OnCommand 0x10089dc0: 0x447 chooses the spectators, 0x433 + row the team of the row (table +0x808).
	enum
	{
		CMD_FIRST_TEAM_ROW = 0x433,
		CMD_SPECTATORS = 0x447,
	};

	const uint8 kTeamChangeSub = 0x51;

	std::string Number(int n)
	{
		char sz[16];
		LTSNPrintF(sz, sizeof(sz), "%d", n);
		return sz;
	}
}

CScreenTDMTeamSelect::CScreenTDMTeamSelect()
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

std::string CScreenTDMTeamSelect::RetailText(int nId) const
{
	char szText[256];
	if (!LoadRetailString(nId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("TDMTeamSelect: retail string %d is missing.", nId);
		return std::string(" ");
	}
	return szText;
}

uint32 CScreenTDMTeamSelect::LayoutColor(const char* szColor, const char* szAlpha) const
{
	LTVector vColor = g_pLayoutMgr->GetScreenCustomVector((eScreenID)m_nScreenID, szColor);
	float fAlpha = szAlpha ? g_pLayoutMgr->GetScreenCustomFloat((eScreenID)m_nScreenID, szAlpha) : 1.0f;
	return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
}

CLTGUIColumnCtrl* CScreenTDMTeamSelect::AddRow(uint32 dwCommand, int nHelpId, LTIntPt pos, uint8 nFontSize, uint32 nColor)
{
	CLTGUIColumnCtrl* pRow = AddColumnCtrl(dwCommand, nHelpId, pos, dwCommand == 0);
	pRow->SetFont(LTNULL, nFontSize);
	pRow->SetColors(m_SelectedColor, nColor, nColor);
	return pRow;
}

// The frames and columns come from the layout section [TDMTeamSelect]. The headers come from OnFocus 0x10089e60.
LTBOOL CScreenTDMTeamSelect::Build()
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
	m_pTeamHeader->AddColumn(RetailText(kStrRoundsWon).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "RoundsWonColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(RetailText(kStrPlayers).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "PlayerColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(RetailText(kStrDerezzes).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "FragsColumn"), LTTRUE);
	m_pTeamHeader->AddColumn(RetailText(kStrPing).c_str(), (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "PingColumn"), LTTRUE);
	m_pTeamHeader->Enable(LTFALSE);
	pos.y += nHeaderSize + 4;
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

// Retail refresh 0x1008a030: one line with the team name, then one line for each member. Each line chooses the
// team. Returns the next free row.
// Retail column 1 of the team line is "%d / %d": the rounds won and the round count of the client Derez object
// (0x1008ab56). The team derezzes (+0x0c) in column 3 and the
// member count in column 2 are port additions.
int CScreenTDMTeamSelect::AddTeamLines(int nRow, int nTeam, int nLocalTeam)
{
	if (nRow >= kMaxTeamRows)
		return nRow;
	const TronTeamRecord& team = CTronClientTeams::Instance().GetTeam(nTeam);
	const uint32 nTeamColor = (nTeam == nLocalTeam) ? m_nPlayerTextColor : m_nTextColor;

	CLTGUIColumnCtrl* pRow = m_pTeamRows[nRow];
	pRow->SetString(0, CTronClientTeams::Instance().GetTeamName(nTeam).c_str());
	char szRounds[32];
	snprintf(szRounds, sizeof(szRounds), "%d / %d", CTronClientTeams::Instance().GetRoundsWon(nTeam), CTronClientTeams::Instance().GetRoundsPlayed());
	pRow->SetString(1, szRounds);
	pRow->SetString(2, Number((int)team.lstMembers.size()).c_str());
	pRow->SetString(3, Number(team.nScore).c_str());
	pRow->SetString(4, " ");
	pRow->SetColors(m_SelectedColor, nTeamColor, nTeamColor);
	pRow->Show(LTTRUE);
	m_nRowTeam[nRow++] = nTeam;

	uint32 nLocalId = 0;
	g_pLTClient->GetLocalClientID(&nLocalId);
	for (size_t i = 0; i < team.lstMembers.size() && nRow < kMaxTeamRows; i++)
	{
		CLIENT_INFO* pInfo = g_pInterfaceMgr->GetClientInfoMgr()->GetClientByID(team.lstMembers[i]);
		if (!pInfo)
			continue;
		const uint32 nColor = (pInfo->nID == nLocalId) ? m_nPlayerTextColor : m_nTextColor;
		pRow = m_pTeamRows[nRow];
		pRow->SetString(0, " ");
		pRow->SetString(1, " ");
		pRow->SetString(2, pInfo->sName.c_str());
		pRow->SetString(3, Number(pInfo->sScore.GetFrags()).c_str());
		pRow->SetString(4, Number(pInfo->nPing).c_str());
		pRow->SetColors(m_SelectedColor, nColor, nColor);
		pRow->Show(LTTRUE);
		m_nRowTeam[nRow++] = nTeam;
	}
	return nRow;
}

void CScreenTDMTeamSelect::Refresh()
{
	CTronClientTeams& teams = CTronClientTeams::Instance();
	m_nRevision = teams.GetRevision();
	uint32 nLocalId = 0;
	g_pLTClient->GetLocalClientID(&nLocalId);
	const int nLocalTeam = teams.GetTeamOfClient(nLocalId);

	for (int i = 0; i < kMaxTeamRows; i++)
	{
		m_pTeamRows[i]->Show(LTFALSE);
		m_nRowTeam[i] = -1;
	}
	int nRow = AddTeamLines(0, teams.GetTeamA(), nLocalTeam);
	AddTeamLines(nRow, teams.GetTeamB(), nLocalTeam);

	int nSpectators = 0;
	for (CLIENT_INFO* pInfo = g_pInterfaceMgr->GetClientInfoMgr()->GetFirstClient(); pInfo; pInfo = pInfo->pNext)
	{
		if (teams.GetTeamOfClient(pInfo->nID) != TronTeamRecord::kSpectatorTeam || nSpectators >= kMaxSpectatorRows)
			continue;
		const uint32 nColor = (pInfo->nID == nLocalId) ? m_nPlayerTextColor : m_nTextColor;
		m_pSpectatorRows[nSpectators]->SetString(0, pInfo->sName.c_str());
		m_pSpectatorRows[nSpectators]->SetString(1, Number(pInfo->nPing).c_str());
		m_pSpectatorRows[nSpectators]->SetColors(m_nPlayerTextColor, nColor, m_nTextColor);
		nSpectators++;
	}
	for (int i = nSpectators; i < kMaxSpectatorRows; i++)
	{
		m_pSpectatorRows[i]->SetString(0, " ");
		m_pSpectatorRows[i]->SetString(1, " ");
	}
}

void CScreenTDMTeamSelect::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char* buffer, int bufLen)
{
	if ((dwHelpId == kStrHelp || dwHelpId == kStrJoinSpectators) && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

void CScreenTDMTeamSelect::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
		Refresh();
	CBaseScreen::OnFocus(bFocus);
}

// Retail Render 0x1008a000 refreshes the lists when the team data changed.
LTBOOL CScreenTDMTeamSelect::Render(HSURFACE hDestSurf)
{
	if (m_nRevision != CTronClientTeams::Instance().GetRevision())
		Refresh();
	return CBaseScreen::Render(hDestSurf);
}

// Retail 0x100f1d50: message 200, sub id 0x51, the local client id and the team.
void CScreenTDMTeamSelect::SendTeam(int nTeam)
{
	uint32 nLocalId = 0;
	g_pLTClient->GetLocalClientID(&nLocalId);
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DISC_ARENA);
	cMsg.Writeuint8(kTeamChangeSub);
	cMsg.Writeuint32(nLocalId);
	cMsg.Writeuint8((uint8)nTeam);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	g_pLTClient->CPrint("TDMTeamSelect: client %u asks for team %d.", nLocalId, nTeam);
}

// Retail 0x10089dc0. The screen stays open after a choice.
uint32 CScreenTDMTeamSelect::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_SPECTATORS)
	{
		SendTeam(TronTeamRecord::kSpectatorTeam);
		return 1;
	}
	if (dwCommand >= CMD_FIRST_TEAM_ROW && dwCommand < CMD_FIRST_TEAM_ROW + kMaxTeamRows)
	{
		const int nTeam = m_nRowTeam[dwCommand - CMD_FIRST_TEAM_ROW];
		if (nTeam >= 0)
			SendTeam(nTeam);
		return 1;
	}
	return CBaseScreen::OnCommand(dwCommand, dwParam1, dwParam2);
}
