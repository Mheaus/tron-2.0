// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDiscMatches.cpp
//
// PURPOSE : The match list of Disc Arena and Disc Tournament (retail CHUDDiscMatches)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDDiscMatches.h"
#include "HUDMgr.h"
#include "InterfaceMgr.h"
#include "GameClientShell.h"
#include "RetailStrings.h"
#include "DiscArenaClient.h"
#include "CommandIDs.h"

namespace
{
	const char* const kLayoutTag = "DiscMatches";

	struct Column { int nStr; uint16 nWidth; };
	// Retail UpdateLayout 0x100295bc..0x10029601: the game line of Disc Arena (Total Time, Matches to Win).
	const Column kTimeColumns[] = { { 3279, 200 }, { 3280, 200 } };
	// Retail 0x100296dc..0x100297de: Arena, Match Time, team, "vs." column, team, Round.
	const Column kMatchColumns[] = { { 3281, 75 }, { 3278, 90 }, { 0, 100 }, { 3282, 40 }, { 0, 100 }, { 3283, 50 } };
	enum { kColArena, kColTime, kColTeamA, kColVersus, kColTeamB, kColRound, kNumMatchColumns };
	const int kStrVersus = 3303;

	// Retail Init 0x1002823b..0x10028258: the background of a team name.
	const uint32 kNameBackColor = 0x80404040;
	// Retail Render 0x10029056: 16 x 16 circles.
	const float kCircleSize = 16.0f;
	const int kPadding = 8;
	const int kCircleGap = 2;

	bool IsDiscArenaGame()
	{
		if (!g_pGameClientShell)
			return false;
		const GameType eType = g_pGameClientShell->GetGameType();
		return eType == eGameTypeDiscArena || eType == eGameTypeDiscTournament;
	}

	std::string ClockText(float fSeconds)
	{
		if (fSeconds < 0.0f)
			return "-";
		const int nSeconds = (int)fSeconds;
		char szText[32];
		LTSNPrintF(szText, sizeof(szText), "%d:%02d", nSeconds / 60, nSeconds % 60);
		return szText;
	}

	uint32 LayoutColor(const char* sColor, const char* sAlpha)
	{
		LTVector vColor = g_pLayoutMgr->GetVector(kLayoutTag, sColor);
		float fAlpha = sAlpha ? g_pLayoutMgr->GetFloat(kLayoutTag, sAlpha) : 1.0f;
		return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	}

	void AddColumns(CLTGUIColumnCtrl& ctrl, const Column* pColumns, int nCount, bool bHeader)
	{
		ctrl.RemoveAllColumns();
		for (int i = 0; i < nCount; i++)
		{
			std::string sText = (bHeader && pColumns[i].nStr) ? RetailString(pColumns[i].nStr) : std::string(" ");
			ctrl.AddColumn(sText.c_str(), pColumns[i].nWidth, LTTRUE);
		}
	}

	int ColumnX(const Column* pColumns, int nColumn)
	{
		int x = 0;
		for (int i = 0; i < nColumn; i++)
			x += pColumns[i].nWidth;
		return x;
	}
}

CHUDDiscMatches::CHUDDiscMatches()
{
	m_UpdateFlags = kHUDFrame;
	m_eLevel = kHUDRenderText;
	m_hEmpty = LTNULL;
	m_hFull = LTNULL;
	m_nFontSize = 14;
	m_nTextColor = argbWhite;
	m_fScale = 0.0f;
	m_nRowsShown = 0;
	m_bTournament = false;
	m_bShown = false;
	m_bForced = false;
	m_bInited = false;
	memset(m_bCircleShown, 0, sizeof(m_bCircleShown));
	memset(m_bCircleFull, 0, sizeof(m_bCircleFull));
}

LTBOOL CHUDDiscMatches::Init()
{
	m_hEmpty = g_pInterfaceResMgr->GetTexture("Interface\\hud\\circle_empty.dtx");
	m_hFull = g_pInterfaceResMgr->GetTexture("Interface\\hud\\circle_full.dtx");
	if (!m_hEmpty || !m_hFull)
		g_pLTClient->CPrint("DiscMatches: a score circle texture is missing. The list shows no circles.");
	for (int m = 0; m < kMaxMatches; m++)
	{
		for (int s = 0; s < 2; s++)
		{
			g_pDrawPrim->SetRGBA(&m_NameBack[m][s], kNameBackColor);
			for (int c = 0; c < kMaxCircles; c++)
			{
				g_pDrawPrim->SetRGBA(&m_Circles[m][s][c], argbWhite);
				g_pDrawPrim->SetUVWH(&m_Circles[m][s][c], 0.0f, 0.0f, 1.0f, 1.0f);
			}
		}
	}
	UpdateLayout();
	return LTTRUE;
}

void CHUDDiscMatches::Term()
{
	if (!m_bInited)
		return;
	m_Frame.Destroy();
	m_TimeHeader.Destroy();
	m_TimeValues.Destroy();
	m_MatchHeader.Destroy();
	for (int i = 0; i < kMaxMatches; i++)
		m_Rows[i].Destroy();
	m_bInited = false;
}

void CHUDDiscMatches::UpdateLayout()
{
	m_BasePos = g_pLayoutMgr->GetPoint(kLayoutTag, "BasePos");
	m_nFontSize = (uint8)g_pLayoutMgr->GetInt(kLayoutTag, "FontSize");
	m_nTextColor = LayoutColor("TextColor", LTNULL);
	CUIFont* pFont = g_pInterfaceResMgr->GetFont((uint8)g_pLayoutMgr->GetInt(kLayoutTag, "Font"));

	if (!m_bInited)
	{
		m_Frame.Create(LayoutColor("FrameColor", "FrameAlpha"), 32, 32);
		m_TimeHeader.Create(0, 0, pFont, m_nFontSize, LTNULL);
		m_TimeValues.Create(0, 0, pFont, m_nFontSize, LTNULL);
		m_MatchHeader.Create(0, 0, pFont, m_nFontSize, LTNULL);
		for (int i = 0; i < kMaxMatches; i++)
			m_Rows[i].Create(0, 0, pFont, m_nFontSize, LTNULL);
		m_bInited = true;
	}
	m_TimeHeader.SetColors(m_nTextColor, m_nTextColor, m_nTextColor);
	m_TimeValues.SetColors(m_nTextColor, m_nTextColor, m_nTextColor);
	m_MatchHeader.SetColors(m_nTextColor, m_nTextColor, m_nTextColor);
	AddColumns(m_TimeHeader, kTimeColumns, ARRAY_LEN(kTimeColumns), true);
	AddColumns(m_TimeValues, kTimeColumns, ARRAY_LEN(kTimeColumns), false);
	AddColumns(m_MatchHeader, kMatchColumns, kNumMatchColumns, true);
	for (int i = 0; i < kMaxMatches; i++)
	{
		m_Rows[i].SetColors(m_nTextColor, m_nTextColor, m_nTextColor);
		AddColumns(m_Rows[i], kMatchColumns, kNumMatchColumns, false);
		m_Rows[i].SetString(kColVersus, RetailString(kStrVersus).c_str());
	}
	m_fScale = 0.0f;
	PlaceControls();
}

// The port puts the score circles of a match on the line under its row, below each team name.
// Retail draws them with the row (Render 0x10028f48..0x100290bb); their exact place is not decoded.
void CHUDDiscMatches::PlaceControls()
{
	LTIntPt pos = m_BasePos;
	const int nLine = m_nFontSize + 2;
	m_bTournament = g_pGameClientShell && g_pGameClientShell->GetGameType() == eGameTypeDiscTournament;
	if (!m_bTournament)
	{
		m_TimeHeader.SetBasePos(pos);
		pos.y += nLine;
		m_TimeValues.SetBasePos(pos);
		pos.y += nLine + kPadding;
	}
	m_MatchHeader.SetBasePos(pos);
	pos.y += nLine + kPadding;
	for (int i = 0; i < kMaxMatches; i++)
	{
		m_Rows[i].SetBasePos(pos);
		pos.y += nLine + (int)kCircleSize + kCircleGap * 2;
	}
	m_Frame.SetBasePos(LTIntPt(m_BasePos.x - kPadding, m_BasePos.y - kPadding));
}

void CHUDDiscMatches::PlaceCircles(int nRow, int nSide, int nPoints, int nScore)
{
	const float fScale = m_fScale;
	const int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	const int nColumn = nSide ? kColTeamB : kColTeamA;
	const float x0 = (float)(m_BasePos.x + ColumnX(kMatchColumns, nColumn));
	const float y0 = (float)(m_Rows[nRow].GetBasePos().y + m_nFontSize + 2 + kCircleGap);
	const float fBackY = (float)m_Rows[nRow].GetBasePos().y;
	g_pDrawPrim->SetXYWH(&m_NameBack[nRow][nSide], x0 * fScale + nOffset, fBackY * fScale,
		(float)(kMatchColumns[nColumn].nWidth - kCircleGap) * fScale, (float)(m_nFontSize + 2) * fScale);
	for (int c = 0; c < kMaxCircles; c++)
	{
		m_bCircleShown[nRow][nSide][c] = (c < nPoints);
		const float x = x0 + c * (kCircleSize + kCircleGap);
		g_pDrawPrim->SetXYWH(&m_Circles[nRow][nSide][c], x * fScale + nOffset, y0 * fScale, kCircleSize * fScale, kCircleSize * fScale);
		g_pDrawPrim->SetRGBA(&m_Circles[nRow][nSide][c], argbWhite);
		m_bCircleFull[nRow][nSide][c] = (c < nScore);
	}
}

void CHUDDiscMatches::FillRows()
{
	CDiscArenaClient& arena = CDiscArenaClient::Instance();
	const float fNow = g_pLTClient->GetTime();
	char szText[64];

	if (!m_bTournament)
	{
		const float fEnd = arena.GetGameEndTime();
		m_TimeValues.SetString(0, ClockText(fEnd > 0.0f ? fEnd - fNow : -1.0f).c_str());
		LTSNPrintF(szText, sizeof(szText), "%d", (int)arena.GetLimit());
		m_TimeValues.SetString(1, szText);
	}

	const std::vector<CDiscArenaClient::MatchInfo>& lstMatches = arena.GetMatches();
	m_nRowsShown = (int)LTMIN(lstMatches.size(), (size_t)kMaxMatches);
	static bool s_bLogged = false;
	if (!s_bLogged && lstMatches.size() > (size_t)kMaxMatches)
	{
		g_pLTClient->CPrint("DiscMatches: %d matches run. The list shows the first %d, as retail.", (int)lstMatches.size(), (int)kMaxMatches);
		s_bLogged = true;
	}
	for (int i = 0; i < m_nRowsShown; i++)
	{
		const CDiscArenaClient::MatchInfo& match = lstMatches[i];
		CLTGUIColumnCtrl& row = m_Rows[i];
		LTSNPrintF(szText, sizeof(szText), "%d", match.nArena + 1);
		row.SetString(kColArena, szText);
		row.SetString(kColTime, ClockText(match.fEndTime - fNow).c_str());
		row.SetString(kColTeamA, arena.GetTeamName(match.nTeam[0]).c_str());
		row.SetString(kColTeamB, arena.GetTeamName(match.nTeam[1]).c_str());
		// Retail 0x100290d5..0x10029116: "(%d/%d)" only in Disc Tournament.
		if (match.bTournament && match.nRounds > 0)
			LTSNPrintF(szText, sizeof(szText), "(%d/%d)", (int)match.nRound + 1, (int)match.nRounds);
		else
			LTStrCpy(szText, " ", sizeof(szText));
		row.SetString(kColRound, szText);
		const int nPoints = LTMIN((int)match.nPointsPerMatch, (int)kMaxCircles);
		for (int s = 0; s < 2; s++)
			PlaceCircles(i, s, nPoints, match.nScore[s]);
	}
}

void CHUDDiscMatches::Update()
{
	m_bShown = false;
	if (!m_bInited || !IsDiscArenaGame())
		return;
	// Retail Render 0x10028383..0x100283a2: the key is held and the chat input is closed.
	const bool bKey = g_pLTClient->IsCommandOn(COMMAND_ID_TOGGLE_MATCHES) != LTFALSE;
	const bool bChat = g_pChatInput && g_pChatInput->IsVisible();
	m_bShown = m_bForced || (bKey && !bChat);
	if (!m_bShown)
		return;

	const bool bTournament = g_pGameClientShell->GetGameType() == eGameTypeDiscTournament;
	const float fScale = g_pInterfaceResMgr->GetYRatio();
	if (bTournament != m_bTournament)
	{
		PlaceControls();
		m_fScale = 0.0f;
	}
	if (fScale != m_fScale)
	{
		m_fScale = fScale;
		const int nOffset = g_pInterfaceResMgr->Get4x3Offset();
		m_Frame.ApplyPosition(fScale, nOffset);
		m_TimeHeader.ApplyPosition(fScale, nOffset);
		m_TimeValues.ApplyPosition(fScale, nOffset);
		m_MatchHeader.ApplyPosition(fScale, nOffset);
		for (int i = 0; i < kMaxMatches; i++)
			m_Rows[i].ApplyPosition(fScale, nOffset);
	}
	FillRows();

	int nWidth = ColumnX(kMatchColumns, kNumMatchColumns);
	if (!m_bTournament)
		nWidth = LTMAX(nWidth, ColumnX(kTimeColumns, ARRAY_LEN(kTimeColumns)));
	int nBottom = m_MatchHeader.GetBasePos().y + m_nFontSize + 2;
	if (m_nRowsShown > 0)
		nBottom = m_Rows[m_nRowsShown - 1].GetBasePos().y + m_nFontSize + 2 + (int)kCircleSize + kCircleGap;
	m_Frame.SetSize((uint16)(nWidth + 2 * kPadding), (uint16)(nBottom - m_BasePos.y + 2 * kPadding));
}

void CHUDDiscMatches::Render()
{
	if (!m_bShown || !m_bVisible)
		return;
	m_Frame.Render();
	if (!m_bTournament)
	{
		m_TimeHeader.Render();
		m_TimeValues.Render();
	}
	m_MatchHeader.Render();

	SetRenderState();
	g_pDrawPrim->SetTexture(LTNULL);
	for (int i = 0; i < m_nRowsShown; i++)
	{
		for (int s = 0; s < 2; s++)
			g_pDrawPrim->DrawPrim(&m_NameBack[i][s]);
	}
	for (int i = 0; i < m_nRowsShown; i++)
		m_Rows[i].Render();

	SetRenderState();
	for (int i = 0; i < m_nRowsShown; i++)
	{
		for (int s = 0; s < 2; s++)
		{
			for (int c = 0; c < kMaxCircles; c++)
			{
				if (!m_bCircleShown[i][s][c])
					continue;
				g_pDrawPrim->SetTexture(m_bCircleFull[i][s][c] ? m_hFull : m_hEmpty);
				g_pDrawPrim->DrawPrim(&m_Circles[i][s][c]);
			}
		}
	}
}

std::string CHUDDiscMatches::GetText()
{
	std::string sText;
	if (!m_bInited)
		return sText;
	auto addRow = [&sText](CLTGUIColumnCtrl& row, int nColumns)
	{
		if (!sText.empty())
			sText += "; ";
		for (int c = 0; c < nColumns; c++)
		{
			if (c)
				sText += " | ";
			const char* szColumn = row.GetString((uint8)c);
			sText += szColumn ? szColumn : "";
		}
	};
	if (!m_bTournament)
	{
		addRow(m_TimeHeader, ARRAY_LEN(kTimeColumns));
		addRow(m_TimeValues, ARRAY_LEN(kTimeColumns));
	}
	addRow(m_MatchHeader, kNumMatchColumns);
	for (int i = 0; i < m_nRowsShown; i++)
	{
		addRow(m_Rows[i], kNumMatchColumns);
		std::string sCircles;
		for (int s = 0; s < 2; s++)
		{
			sCircles += s ? " / " : " circles ";
			for (int c = 0; c < kMaxCircles; c++)
			{
				if (m_bCircleShown[i][s][c])
					sCircles += m_bCircleFull[i][s][c] ? "o" : ".";
			}
		}
		sText += sCircles;
	}
	return sText;
}
