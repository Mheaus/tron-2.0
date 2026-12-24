// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDerezScores.cpp
//
// PURPOSE : Score board of the Tron multiplayer games (retail CHUDDeathmatchScores)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDDerezScores.h"
#include "HUDMgr.h"
#include "InterfaceMgr.h"
#include "RetailStrings.h"

#include <algorithm>
#include <vector>

namespace
{
	const char* const kLayoutTag = "DiscScores";

	// Retail CSHELL 0x100276ee..0x10027774: the header columns of the board, in this order, with their widths.
	const struct { int nStr; uint16 nWidth; } kColumns[CHUDDerezScores::kNumColumns] =
	{
		{ 3263, 70 },	// Derezzes
		{ 386, 145 },	// Players
		{ 387, 50 },	// Ping
		{ 3715, 90 },	// Rounds Won
	};

	const int kPadding = 8;

	uint32 LayoutColor(const char* sColor, const char* sAlpha)
	{
		LTVector vColor = g_pLayoutMgr->GetVector(kLayoutTag, sColor);
		float fAlpha = sAlpha ? g_pLayoutMgr->GetFloat(kLayoutTag, sAlpha) : 1.0f;
		return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	}

	// The rows in the order of the board: the most derezzes first.
	std::vector<CLIENT_INFO*> SortedClients()
	{
		std::vector<CLIENT_INFO*> aClients;
		CClientInfoMgr* pMgr = g_pInterfaceMgr->GetClientInfoMgr();
		for (CLIENT_INFO* pCI = pMgr ? pMgr->GetFirstClient() : LTNULL; pCI; pCI = pCI->pNext)
			aClients.push_back(pCI);
		std::stable_sort(aClients.begin(), aClients.end(), [](CLIENT_INFO* a, CLIENT_INFO* b)
		{
			return a->sScore.GetFrags() > b->sScore.GetFrags();
		});
		return aClients;
	}
}

CHUDDerezScores::CHUDDerezScores()
{
	memset(m_nColumnWidth, 0, sizeof(m_nColumnWidth));
	m_nWidth = 0;
	m_nBorderSize = 0;
	m_nRowTextColor = argbWhite;
	m_nLocalTextColor = argbWhite;
	m_bDerezInited = false;
	m_nRowsShown = 0;
}

LTBOOL CHUDDerezScores::Init()
{
	m_bDerezInited = false;
	UpdateLayout();
	return LTTRUE;
}

void CHUDDerezScores::Term()
{
	if (!m_bDerezInited)
		return;
	m_Background.Destroy();
	m_Border.Destroy();
	m_DerezHeader.Destroy();
	for (int i = 0; i < kMaxPlayers; i++)
		m_Rows[i].Destroy();
	m_bDerezInited = false;
}

void CHUDDerezScores::UpdateLayout()
{
	m_BasePos = g_pLayoutMgr->GetPoint(kLayoutTag, "BasePos");
	m_nBaseFontSize = (uint8)g_pLayoutMgr->GetInt(kLayoutTag, "FontSize");
	CUIFont* pFont = g_pInterfaceResMgr->GetFont((uint8)g_pLayoutMgr->GetInt(kLayoutTag, "Font"));
	m_nRowTextColor = LayoutColor("TextColor", LTNULL);
	m_nLocalTextColor = m_nRowTextColor;
	m_nBorderSize = (uint8)g_pLayoutMgr->GetInt(kLayoutTag, "BackroundBorderFrameSize");

	m_nWidth = 0;
	for (int c = 0; c < kNumColumns; c++)
	{
		m_nColumnWidth[c] = kColumns[c].nWidth;
		m_nWidth += kColumns[c].nWidth;
	}
	m_nWidth += 2 * kPadding;

	if (m_bDerezInited)
		return;

	m_Background.Create(LayoutColor("BackroundFrameColor", "BackroundFrameAlpha"), m_nWidth, 32);
	m_Border.Create(LayoutColor("FrameColor", "FrameAlpha"), m_nWidth, 32);
	m_Border.SetBorder(m_nBorderSize, LayoutColor("BackroundBorderFrameColor", "BackroundBorderFrameAlpha"));

	m_DerezHeader.Create(0, 0, pFont, m_nBaseFontSize, LTNULL);
	m_DerezHeader.SetColors(m_nRowTextColor, m_nRowTextColor, m_nRowTextColor);
	for (int c = 0; c < kNumColumns; c++)
	{
		std::string sText = RetailString(kColumns[c].nStr);
		m_DerezHeader.AddColumn(sText.c_str(), m_nColumnWidth[c], LTTRUE);
	}
	for (int i = 0; i < kMaxPlayers; i++)
	{
		m_Rows[i].Create(0, 0, pFont, m_nBaseFontSize, LTNULL);
		m_Rows[i].SetColors(m_nRowTextColor, m_nRowTextColor, m_nRowTextColor);
		for (int c = 0; c < kNumColumns; c++)
			m_Rows[i].AddColumn(" ", m_nColumnWidth[c], LTTRUE);
		m_Rows[i].Show(LTFALSE);
	}
	m_bDerezInited = true;
	m_fScale = 0.0f;
	PlaceControls();

	static bool s_bLogged = false;
	if (!s_bLogged)
		g_pLTClient->CPrint("DerezScores: the port does not count the rounds that each program won. The Rounds Won column shows 0.");
	s_bLogged = true;
}

void CHUDDerezScores::Show(bool bDraw, bool bScreen)
{
	if (bDraw)
		m_nDraw++;
	else if (m_nDraw > 0)
		m_nDraw--;
	m_bScreen = bScreen;
	Update();
}

void CHUDDerezScores::PlaceControls()
{
	LTIntPt pos = m_BasePos;
	m_Background.SetBasePos(LTIntPt(pos.x - kPadding, pos.y - kPadding));
	m_Border.SetBasePos(LTIntPt(pos.x - kPadding, pos.y - kPadding));
	m_DerezHeader.SetBasePos(pos);
	pos.y += m_nBaseFontSize + kPadding;
	for (int i = 0; i < kMaxPlayers; i++)
	{
		m_Rows[i].SetBasePos(pos);
		pos.y += m_nBaseFontSize + 2;
	}
}

void CHUDDerezScores::Update()
{
	if (m_nDraw <= 0 || !m_bDerezInited)
		return;

	float fScale = g_pInterfaceResMgr->GetYRatio();
	int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	if (fScale != m_fScale)
	{
		m_fScale = fScale;
		m_Background.ApplyPosition(fScale, nOffset);
		m_Border.ApplyPosition(fScale, nOffset);
		m_DerezHeader.ApplyPosition(fScale, nOffset);
		for (int i = 0; i < kMaxPlayers; i++)
			m_Rows[i].ApplyPosition(fScale, nOffset);
	}

	std::vector<CLIENT_INFO*> aClients = SortedClients();
	m_nRowsShown = (int)LTMIN(aClients.size(), (size_t)kMaxPlayers);
	for (int i = 0; i < kMaxPlayers; i++)
	{
		if (i >= m_nRowsShown)
		{
			m_Rows[i].Show(LTFALSE);
			continue;
		}
		CLIENT_INFO* pCI = aClients[i];
		char szText[64];
		snprintf(szText, sizeof(szText), "%d", (int)pCI->sScore.GetFrags());
		m_Rows[i].SetString(0, szText);
		m_Rows[i].SetString(1, pCI->sName.c_str());
		snprintf(szText, sizeof(szText), "%d", (int)pCI->nPing);
		m_Rows[i].SetString(2, szText);
		m_Rows[i].SetString(3, "0");
		m_Rows[i].Show(LTTRUE);
	}

	uint16 nHeight = (uint16)((m_nBaseFontSize + kPadding) + m_nRowsShown * (m_nBaseFontSize + 2) + 2 * kPadding);
	m_Background.SetSize(m_nWidth, nHeight);
	m_Border.SetSize(m_nWidth, nHeight);
}

void CHUDDerezScores::Render()
{
	g_pChatMsgs->CanDraw(true);
	if (m_nDraw <= 0 || !m_bDerezInited)
		return;
	g_pChatMsgs->CanDraw(false);

	m_Background.Render();
	m_Border.Render();
	m_DerezHeader.Render();
	for (int i = 0; i < m_nRowsShown; i++)
		m_Rows[i].Render();
}

std::string CHUDDerezScores::GetText()
{
	std::string sText;
	if (!m_bDerezInited)
		return sText;
	for (int r = -1; r < m_nRowsShown; r++)
	{
		CLTGUIColumnCtrl& row = r < 0 ? m_DerezHeader : m_Rows[r];
		if (!sText.empty())
			sText += "; ";
		for (int c = 0; c < kNumColumns; c++)
		{
			if (c)
				sText += " | ";
			const char* szColumn = row.GetString((uint8)c);
			sText += szColumn ? szColumn : "";
		}
	}
	return sText;
}
