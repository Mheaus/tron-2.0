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
#include "GameClientShell.h"
#include "ClientInfoMgr.h"
#include "TronClientTeams.h"
#include "LightCycleMPClient.h"
#include "DiscArenaClient.h"

#include <algorithm>
#include <vector>

namespace
{
	const char* const kLayoutTag = "DiscScores";

	// Retail CSHELL 0x100276ee..0x10027774: the header columns of the board, in this order, with their widths.
	struct Column { int nStr; uint16 nWidth; };
	const Column kColumns[] =
	{
		{ 3263, 70 },	// Derezzes
		{ 386, 145 },	// Players
		{ 387, 50 },	// Ping
		{ 3715, 90 },	// Rounds Won
	};
	// Retail CSHELL 0x10038150..0x100381e4. The widths are ScoreColumn1..5 of [MultiplayerLightCycleScores].
	const Column kLightCycleColumns[] =
	{
		{ 695, 135 },	// Name
		{ 696, 85 },	// Race Points
		{ 697, 85 },	// Total Points
		{ 699, 85 },	// Races Won
		{ 387, 85 },	// Ping
	};
	const char* const kLightCycleLayoutTag = "MultiplayerLightCycleScores";
	// Retail CHUDTeamDeathmatchScores (vtable 0x101eb2a4), layout 0x1003f0de..0x1003f1ab. It also reads [DiscScores].
	const Column kTeamColumns[] =
	{
		{ 3272, 130 },	// Team
		{ 3263, 70 },	// Derezzes
		{ 3715, 90 },	// Rounds Won
		{ 386, 130 },	// Players
		{ 3263, 70 },	// Derezzes
		{ 387, 50 },	// Ping
	};

	// Retail CHUDDiscScores layout 0x1002ab50: Team, Matches Won, Players, Derezzes, Wins, Status, Ping.
	const Column kDiscColumns[] =
	{
		{ 3272, 100 },
		{ 3273, 90 },
		{ 386, 145 },
		{ 3263, 70 },
		{ 693, 60 },
		{ 3274, 50 },
		{ 387, 50 },
	};
	enum { kDiscTeam, kDiscMatchesWon, kDiscPlayer, kDiscDerezzes, kDiscWins, kDiscStatus, kDiscPing };
	// Retail layout 0x1002ab50: the key lines Playing (3306), Waiting for next match (3307), and Waiting for next
	// tournament (3308) or Waiting for next game (3317), each with a 20 pixel icon, at KeyPos.
	const int kKeyStrings[] = { 3306, 3307, 3308 };
	const int kStrWaitGame = 3317;
	const int kKeyIconSize = 20;
	const float kStatusIconSize = 16.0f;
	const char* const kStatusTextures[] =
	{
		"interface\\hud\\playing_game.dtx",
		"interface\\hud\\waiting_for_match.dtx",
		"interface\\hud\\waiting_for_tournament.dtx",
	};

	bool IsDiscArenaGame()
	{
		if (!g_pGameClientShell)
			return false;
		const GameType eType = g_pGameClientShell->GetGameType();
		return eType == eGameTypeDiscArena || eType == eGameTypeDiscTournament;
	}

	bool IsLightCycleGame() { return g_pGameClientShell && g_pGameClientShell->GetGameType() == eGameTypeMultiplayerLightcycles; }
	bool IsTeamDerezGame() { return g_pGameClientShell && g_pGameClientShell->GetGameType() == eGameTypeTeamDeathmatch; }

	CHUDDerezScores::Mode CurrentMode()
	{
		if (IsLightCycleGame())
			return CHUDDerezScores::kModeLightCycles;
		if (IsDiscArenaGame())
			return CHUDDerezScores::kModeDiscArena;
		return IsTeamDerezGame() ? CHUDDerezScores::kModeTeamDerez : CHUDDerezScores::kModeDerez;
	}

	std::string Number(int n)
	{
		char szText[16];
		LTSNPrintF(szText, sizeof(szText), "%d", n);
		return szText;
	}

	const int kPadding = 8;
	// Retail CSHELL 0x10217668 puts five spaces before the name of a member. The text layout of the engine removes them.
	const int kMemberIndent = 20;

	uint32 LayoutColor(const char* sColor, const char* sAlpha, const char* szTag = kLayoutTag)
	{
		LTVector vColor = g_pLayoutMgr->GetVector(szTag, sColor);
		float fAlpha = sAlpha ? g_pLayoutMgr->GetFloat(szTag, sAlpha) : 1.0f;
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
	m_nRowGaps = 0;
	m_nNumColumns = 0;
	m_eMode = kModeDerez;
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
	for (int i = 0; i < kMaxRows; i++)
		m_Rows[i].Destroy();
	for (int k = 0; k < kNumStatus; k++)
		m_KeyText[k].Destroy();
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

	if (m_bDerezInited)
	{
		BuildColumns(m_eMode);
		return;
	}

	m_Background.Create(LayoutColor("BackroundFrameColor", "BackroundFrameAlpha"), 32, 32);
	m_Border.Create(LayoutColor("FrameColor", "FrameAlpha"), 32, 32);
	m_Border.SetBorder(m_nBorderSize, LayoutColor("BackroundBorderFrameColor", "BackroundBorderFrameAlpha"));

	m_DerezHeader.Create(0, 0, pFont, m_nBaseFontSize, LTNULL);
	m_DerezHeader.SetColors(m_nRowTextColor, m_nRowTextColor, m_nRowTextColor);
	for (int i = 0; i < kMaxRows; i++)
	{
		m_Rows[i].Create(0, 0, pFont, m_nBaseFontSize, LTNULL);
		m_Rows[i].SetColors(m_nRowTextColor, m_nRowTextColor, m_nRowTextColor);
		m_Rows[i].Show(LTFALSE);
	}
	for (int k = 0; k < kNumStatus; k++)
	{
		m_hStatus[k] = g_pInterfaceResMgr->GetTexture(kStatusTextures[k]);
		if (!m_hStatus[k])
			g_pLTClient->CPrint("DerezScores: the status icon %s is missing.", kStatusTextures[k]);
		m_KeyText[k].Create(" ", 0, 0, pFont, m_nBaseFontSize, LTNULL);
		m_KeyText[k].SetColors(m_nRowTextColor, m_nRowTextColor, m_nRowTextColor);
		g_pDrawPrim->SetRGBA(&m_KeyIcon[k], argbWhite);
		g_pDrawPrim->SetUVWH(&m_KeyIcon[k], 0.0f, 0.0f, 1.0f, 1.0f);
	}
	for (int i = 0; i < kMaxRows; i++)
	{
		m_eRowStatus[i] = kStatusNone;
		g_pDrawPrim->SetRGBA(&m_StatusIcon[i], argbWhite);
		g_pDrawPrim->SetUVWH(&m_StatusIcon[i], 0.0f, 0.0f, 1.0f, 1.0f);
	}
	m_bDerezInited = true;
	BuildColumns(CurrentMode());
}

void CHUDDerezScores::BuildColumns(Mode eMode)
{
	m_eMode = eMode;
	m_nRowGaps = 0;
	const bool bLightCycles = (eMode == kModeLightCycles);
	const Column* pColumns = kColumns;
	m_nNumColumns = (int)ARRAY_LEN(kColumns);
	switch (eMode)
	{
		case kModeLightCycles: pColumns = kLightCycleColumns; m_nNumColumns = (int)ARRAY_LEN(kLightCycleColumns); break;
		case kModeTeamDerez: pColumns = kTeamColumns; m_nNumColumns = (int)ARRAY_LEN(kTeamColumns); break;
		case kModeDiscArena: pColumns = kDiscColumns; m_nNumColumns = (int)ARRAY_LEN(kDiscColumns); break;
		default: break;
	}
	m_BasePos = g_pLayoutMgr->GetPoint(bLightCycles ? kLightCycleLayoutTag : kLayoutTag, "BasePos");
	m_nWidth = 0;
	m_DerezHeader.RemoveAllColumns();
	for (int i = 0; i < kMaxRows; i++)
	{
		m_Rows[i].RemoveAllColumns();
		m_Rows[i].SetColors(m_nRowTextColor, m_nRowTextColor, m_nRowTextColor);
	}
	for (int c = 0; c < m_nNumColumns; c++)
	{
		char szKey[32];
		snprintf(szKey, sizeof(szKey), "ScoreColumn%d", c + 1);
		int nWidth = bLightCycles ? g_pLayoutMgr->GetInt(kLightCycleLayoutTag, szKey) : 0;
		m_nColumnWidth[c] = (uint16)(nWidth > 0 ? nWidth : pColumns[c].nWidth);
		m_nWidth += m_nColumnWidth[c];
		std::string sText = RetailString(pColumns[c].nStr);
		// Retail CSHELL 0x10038169..0x100381d8 does not clip the light cycle header, so "Races Won" can pass its 85 columns.
		m_DerezHeader.AddColumn(sText.c_str(), m_nColumnWidth[c], bLightCycles ? LTFALSE : LTTRUE);
		for (int i = 0; i < kMaxRows; i++)
			m_Rows[i].AddColumn(" ", m_nColumnWidth[c], LTTRUE);
	}
	m_nWidth += 2 * kPadding;
	// The retail light cycle columns (475) do not fit right of BasePos (190) in the 640 x 480 layout. The port centres the board.
	const int kLayoutWidth = 640;
	if (m_BasePos.x - kPadding + m_nWidth > kLayoutWidth)
		m_BasePos.x = LTMAX(kPadding, (kLayoutWidth - (int)m_nWidth) / 2 + kPadding);
	if (eMode == kModeDiscArena)
	{
		const bool bTournament = g_pGameClientShell->GetGameType() == eGameTypeDiscTournament;
		for (int k = 0; k < kNumStatus; k++)
		{
			const int nStr = (k == kStatusWaitTournament && !bTournament) ? kStrWaitGame : kKeyStrings[k];
			m_sKeyText[k] = RetailString(nStr);
			m_KeyText[k].SetString(m_sKeyText[k].c_str());
		}
	}
	m_fScale = 0.0f;
	PlaceControls();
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
	for (int i = 0; i < kMaxRows; i++)
	{
		m_Rows[i].SetBasePos(pos);
		pos.y += m_nBaseFontSize + 2;
	}
	LTIntPt keyPos = g_pLayoutMgr->GetPoint(kLayoutTag, "KeyPos");
	for (int k = 0; k < kNumStatus; k++)
	{
		m_KeyText[k].SetBasePos(LTIntPt(keyPos.x + kKeyIconSize + 4, keyPos.y + k * kKeyIconSize + (kKeyIconSize - m_nBaseFontSize) / 2));
	}
}

// The status icon of a row sits in the Status column, centred on the line.
void CHUDDerezScores::PlaceStatusIcon(int nRow, Status eStatus)
{
	m_eRowStatus[nRow] = eStatus;
	if (eStatus == kStatusNone)
		return;
	int x = m_BasePos.x;
	for (int c = 0; c < kDiscStatus; c++)
		x += m_nColumnWidth[c];
	const float fY = (float)m_Rows[nRow].GetBasePos().y + (m_nBaseFontSize + 2 - kStatusIconSize) / 2.0f;
	const int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	g_pDrawPrim->SetXYWH(&m_StatusIcon[nRow], x * m_fScale + nOffset, fY * m_fScale, kStatusIconSize * m_fScale, kStatusIconSize * m_fScale);
	g_pDrawPrim->SetUVWH(&m_StatusIcon[nRow], 0.0f, 0.0f, 1.0f, 1.0f);
	g_pDrawPrim->SetRGBA(&m_StatusIcon[nRow], argbWhite);
}

void CHUDDerezScores::PlaceKey()
{
	LTIntPt keyPos = g_pLayoutMgr->GetPoint(kLayoutTag, "KeyPos");
	const int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	for (int k = 0; k < kNumStatus; k++)
	{
		g_pDrawPrim->SetXYWH(&m_KeyIcon[k], keyPos.x * m_fScale + nOffset, (keyPos.y + k * kKeyIconSize) * m_fScale,
			kKeyIconSize * m_fScale, kKeyIconSize * m_fScale);
		m_KeyText[k].ApplyPosition(m_fScale, nOffset);
	}
}

void CHUDDerezScores::Update()
{
	if (m_nDraw <= 0 || !m_bDerezInited)
		return;
	if (CurrentMode() != m_eMode)
		BuildColumns(CurrentMode());

	float fScale = g_pInterfaceResMgr->GetYRatio();
	int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	if (fScale != m_fScale)
	{
		m_fScale = fScale;
		m_Background.ApplyPosition(fScale, nOffset);
		m_Border.ApplyPosition(fScale, nOffset);
		m_DerezHeader.ApplyPosition(fScale, nOffset);
		for (int i = 0; i < kMaxRows; i++)
			m_Rows[i].ApplyPosition(fScale, nOffset);
	}
	if (m_eMode == kModeDiscArena)
		PlaceKey();

	std::vector<CLIENT_INFO*> aClients;
	if (m_eMode == kModeTeamDerez)
		m_nRowsShown = FillTeamRows();
	else if (m_eMode == kModeDiscArena)
		m_nRowsShown = FillDiscRows();
	else if (m_eMode == kModeLightCycles)
		m_nRowsShown = FillCycleRows();
	else
	{
		aClients = SortedClients();
		m_nRowsShown = (int)LTMIN(aClients.size(), (size_t)kMaxPlayers);
	}
	for (int i = (m_eMode == kModeDerez) ? 0 : m_nRowsShown; i < kMaxRows; i++)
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
		m_Rows[i].SetString(3, Number(CTronClientTeams::Instance().GetPlayerRoundsWon(pCI->nID)).c_str());
		m_Rows[i].Show(LTTRUE);
	}

	uint16 nHeight = (uint16)((m_nBaseFontSize + kPadding) + m_nRowsShown * (m_nBaseFontSize + 2) + m_nRowGaps * m_nBaseFontSize + 2 * kPadding);
	m_Background.SetSize(m_nWidth, nHeight);
	m_Border.SetSize(m_nWidth, nHeight);
}

// Retail CSHELL 0x1003df0a..0x1003ebe5. For each team with members, in the order of the client team manager:
// - a spacer row before every team except the first,
// - a team row with the team name in column 1,
// - one row for each member, the most derezzes first. The first member row also has the host team name in
//   quotes, the team derezzes (record +0x0c) and the rounds won of the team.
int CHUDDerezScores::FillTeamRows()
{
	CTronClientTeams& teams = CTronClientTeams::Instance();
	CClientInfoMgr* pMgr = g_pInterfaceMgr->GetClientInfoMgr();
	// Retail 0x100f18db sorts the teams by record +0x0c.
	int aOrder[2] = { teams.GetTeamA(), teams.GetTeamB() };
	if (teams.GetTeam(aOrder[1]).nScore > teams.GetTeam(aOrder[0]).nScore)
		std::swap(aOrder[0], aOrder[1]);

	int nRow = 0;
	int nTeamsShown = 0;
	for (int t = 0; t < 2; t++)
	{
		const TronTeamRecord& team = teams.GetTeam(aOrder[t]);
		std::vector<CLIENT_INFO*> aMembers;
		for (size_t i = 0; i < team.lstMembers.size(); i++)
		{
			CLIENT_INFO* pCI = pMgr ? pMgr->GetClientByID(team.lstMembers[i]) : LTNULL;
			if (pCI)
				aMembers.push_back(pCI);
		}
		if (aMembers.empty())
			continue;
		std::stable_sort(aMembers.begin(), aMembers.end(), [](CLIENT_INFO* a, CLIENT_INFO* b)
		{
			return a->sScore.GetFrags() > b->sScore.GetFrags();
		});

		if (++nTeamsShown > 1 && nRow < kMaxRows)
			m_Rows[nRow++].Show(LTFALSE);
		if (nRow >= kMaxRows)
			break;

		CLTGUIColumnCtrl& teamRow = m_Rows[nRow++];
		teamRow.SetString(0, teams.GetTeamName(aOrder[t]).c_str());
		for (int c = 1; c < m_nNumColumns; c++)
			teamRow.SetString((uint8)c, " ");
		teamRow.Show(LTTRUE);

		for (size_t i = 0; i < aMembers.size() && nRow < kMaxRows; i++)
		{
			CLTGUIColumnCtrl& row = m_Rows[nRow++];
			if (i == 0)
			{
				row.SetString(0, ("\"" + teams.GetHostTeamName(aOrder[t]) + "\"").c_str());
				row.SetString(1, Number(team.nScore).c_str());
				row.SetString(2, Number(teams.GetRoundsWon(aOrder[t])).c_str());
			}
			else
			{
				for (int c = 0; c < 3; c++)
					row.SetString((uint8)c, " ");
			}
			row.SetString(3, aMembers[i]->sName.c_str());
			row.SetString(4, Number(aMembers[i]->sScore.GetFrags()).c_str());
			row.SetString(5, Number(aMembers[i]->nPing).c_str());
			row.Show(LTTRUE);
		}
	}
	return nRow;
}

void CHUDDerezScores::SetCycleRow(int nRow, const std::string& sName, const TronCycleRecord& scores, const std::string& sPing, bool bDerezzed, int nNameIndent)
{
	CLTGUIColumnCtrl& row = m_Rows[nRow];
	row.SetString(0, sName.c_str());
	row.SetString(1, Number(scores.nRaceScore).c_str());
	row.SetString(2, Number(scores.nScore).c_str());
	row.SetString(3, Number(scores.nRaceWins).c_str());
	row.SetString(4, sPing.c_str());
	// Retail CSHELL 0x10038e0b..0x10038e36, 0x1003965c..0x10039685: a derezzed rider or team has the ElimTextColor.
	const uint32 nColor = LayoutColor(bDerezzed ? "ElimTextColor" : "TextColor", LTNULL, kLightCycleLayoutTag);
	row.SetColors(nColor, nColor, nColor);
	const int nRowTop = m_nBaseFontSize + kPadding + nRow * (m_nBaseFontSize + 2) + m_nRowGaps * m_nBaseFontSize;
	const LTIntPt rowPos(m_BasePos.x, m_BasePos.y + nRowTop);
	row.SetBasePos(rowPos);
	row.GetColumn(0)->SetBasePos(LTIntPt(rowPos.x + nNameIndent, rowPos.y));
	row.ApplyPosition(m_fScale, g_pInterfaceResMgr->Get4x3Offset());
	row.Show(LTTRUE);
}

// Retail CSHELL 0x10036a00..0x10036f45 and 0x100f1730. For each team with members, the most points first:
// - teams of one player: one row with the name, the scores and the ping of the player (0x10038800),
// - larger teams: a gap, a team row with the sums of the members, then the members, the most points first (0x10039230).
// Riders with equal points come with the higher number first.
int CHUDDerezScores::FillCycleRows()
{
	CTronClientTeams& teams = CTronClientTeams::Instance();
	CClientInfoMgr* pMgr = g_pInterfaceMgr->GetClientInfoMgr();
	const bool bTeams = CLightCycleMPClient::Instance().GetMaxTeamSize() > 1;

	std::vector<int> aTeams;
	for (int t = TronTeamRecord::kSpectatorTeam - 1; t >= 0; t--)
		aTeams.push_back(t);
	std::stable_sort(aTeams.begin(), aTeams.end(), [&teams](int a, int b)
	{
		const TronTeamRecord& teamA = teams.GetTeam(a);
		const TronTeamRecord& teamB = teams.GetTeam(b);
		if ((teamA.nState == 0) != (teamB.nState == 0))
			return teamA.nState == 0;
		return teamA.nPoints > teamB.nPoints;
	});

	m_nRowGaps = 0;
	int nRow = 0;
	for (size_t t = 0; t < aTeams.size() && nRow < kMaxRows; t++)
	{
		const std::vector<uint32>& lstMembers = teams.GetTeam(aTeams[t]).lstMembers;
		std::vector<std::pair<CLIENT_INFO*, TronCycleRecord> > aMembers;
		TronCycleRecord sum;
		sum.bDerezzed = true;
		for (size_t i = 0; i < lstMembers.size(); i++)
		{
			CLIENT_INFO* pCI = pMgr ? pMgr->GetClientByID(lstMembers[i]) : LTNULL;
			if (!pCI)
				continue;
			const TronCycleRecord record = teams.GetCycleRecord(lstMembers[i]);
			sum.nRaceScore = (int16)(sum.nRaceScore + record.nRaceScore);
			sum.nScore = (int16)(sum.nScore + record.nScore);
			sum.nRaceWins = (int16)(sum.nRaceWins + record.nRaceWins);
			sum.bDerezzed = sum.bDerezzed && record.bDerezzed;
			aMembers.push_back(std::make_pair(pCI, record));
		}
		if (aMembers.empty())
			continue;
		if (!bTeams)
		{
			SetCycleRow(nRow++, aMembers[0].first->sName, aMembers[0].second, Number(aMembers[0].first->nPing), aMembers[0].second.bDerezzed);
			continue;
		}

		std::sort(aMembers.begin(), aMembers.end(), [](const std::pair<CLIENT_INFO*, TronCycleRecord>& a, const std::pair<CLIENT_INFO*, TronCycleRecord>& b)
		{
			return a.second.nScore != b.second.nScore ? a.second.nScore > b.second.nScore : a.first->nID > b.first->nID;
		});
		m_nRowGaps++;
		SetCycleRow(nRow++, CLightCycleMPClient::Instance().GetTeamName(aTeams[t]), sum, "-", sum.bDerezzed);
		for (size_t i = 0; i < aMembers.size() && nRow < kMaxRows; i++)
			SetCycleRow(nRow++, aMembers[i].first->sName, aMembers[i].second, Number(aMembers[i].first->nPing), aMembers[i].second.bDerezzed, kMemberIndent);
	}
	return nRow;
}

// Retail CSHELL 0x1002a1f3..0x1002a8a0. For each team with members, the most match wins first:
// - a team row: the team name, and the match wins of the team (record +0x0c) over the win limit (arena +0x08),
// - one row for each member: name, derezzes (client info +0x66), wins (+0x64), status icon (+0x68), ping.
int CHUDDerezScores::FillDiscRows()
{
	CDiscArenaClient& arena = CDiscArenaClient::Instance();
	CTronClientTeams& teams = CTronClientTeams::Instance();
	CClientInfoMgr* pMgr = g_pInterfaceMgr->GetClientInfoMgr();

	std::vector<int> aTeams;
	for (int t = 0; t < CDiscArenaClient::kNoTeam; t++)
		aTeams.push_back(t);
	std::stable_sort(aTeams.begin(), aTeams.end(), [&teams](int a, int b) { return teams.GetTeam(a).nScore > teams.GetTeam(b).nScore; });

	int nRow = 0;
	char szText[64];
	for (size_t t = 0; t < aTeams.size() && nRow < kMaxRows; t++)
	{
		const int nTeam = aTeams[t];
		std::vector<CLIENT_INFO*> aMembers;
		for (CLIENT_INFO* pCI = pMgr ? pMgr->GetFirstClient() : LTNULL; pCI; pCI = pCI->pNext)
		{
			if (arena.GetTeamOfClient(pCI->nID) == nTeam)
				aMembers.push_back(pCI);
		}
		if (aMembers.empty())
			continue;

		CLTGUIColumnCtrl& teamRow = m_Rows[nRow];
		for (int c = 0; c < m_nNumColumns; c++)
			teamRow.SetString((uint8)c, " ");
		teamRow.SetString(kDiscTeam, arena.GetTeamName(nTeam).c_str());
		LTSNPrintF(szText, sizeof(szText), "%d / %d", (int)teams.GetTeam(nTeam).nScore, (int)arena.GetLimit());
		teamRow.SetString(kDiscMatchesWon, szText);
		teamRow.Show(LTTRUE);
		m_eRowStatus[nRow++] = kStatusNone;

		for (size_t i = 0; i < aMembers.size() && nRow < kMaxRows; i++)
		{
			CLTGUIColumnCtrl& row = m_Rows[nRow];
			for (int c = 0; c < m_nNumColumns; c++)
				row.SetString((uint8)c, " ");
			row.SetString(kDiscPlayer, aMembers[i]->sName.c_str());
			row.SetString(kDiscDerezzes, Number(aMembers[i]->sScore.GetFrags()).c_str());
			row.SetString(kDiscWins, Number(aMembers[i]->nGameWins).c_str());
			row.SetString(kDiscPing, Number(aMembers[i]->nPing).c_str());
			row.Show(LTTRUE);
			// Retail 0x1002ab40: the icon of each player state.
			static const Status kStateIcons[] = { kStatusPlaying, kStatusWaitMatch, kStatusWaitTournament, kStatusPlaying };
			PlaceStatusIcon(nRow, aMembers[i]->nGameState < ARRAY_LEN(kStateIcons) ? kStateIcons[aMembers[i]->nGameState] : kStatusNone);
			nRow++;
		}
	}
	return nRow;
}

// Retail gives each visible row of the boards the back colour 0x80404040 (CSHELL 0x10027176, 0x1003e58a, 0x1008a878).
void CHUDDerezScores::RenderRowBackgrounds()
{
	const uint32 kRowBackColor = 0x80404040;
	g_pDrawPrim->SetTexture(LTNULL);
	SetRenderState();
	for (int i = 0; i < m_nRowsShown; i++)
	{
		if (!m_Rows[i].IsVisible())
			continue;
		LT_POLYF4 back;
		g_pDrawPrim->SetXYWH(&back, (float)m_Rows[i].GetPos().x, (float)m_Rows[i].GetPos().y, (float)m_Rows[i].GetWidth(), (float)m_Rows[i].GetHeight());
		g_pDrawPrim->SetRGBA(&back, kRowBackColor);
		g_pDrawPrim->DrawPrim(&back);
	}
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
	RenderRowBackgrounds();
	for (int i = 0; i < m_nRowsShown; i++)
		m_Rows[i].Render();
	if (m_eMode != kModeDiscArena)
		return;

	for (int k = 0; k < kNumStatus; k++)
		m_KeyText[k].Render();
	SetRenderState();
	for (int k = 0; k < kNumStatus; k++)
	{
		if (!m_hStatus[k])
			continue;
		g_pDrawPrim->SetTexture(m_hStatus[k]);
		g_pDrawPrim->DrawPrim(&m_KeyIcon[k]);
		for (int i = 0; i < m_nRowsShown; i++)
		{
			if (m_eRowStatus[i] != k)
				continue;
			g_pDrawPrim->SetTexture(m_hStatus[k]);
			g_pDrawPrim->DrawPrim(&m_StatusIcon[i]);
		}
	}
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
		for (int c = 0; c < m_nNumColumns; c++)
		{
			if (c)
				sText += " | ";
			const char* szColumn = row.GetString((uint8)c);
			sText += szColumn ? szColumn : "";
		}
		if (m_eMode == kModeDiscArena && r >= 0 && m_eRowStatus[r] != kStatusNone)
		{
			static const char* const kStatusNames[kNumStatus] = { "[icon playing]", "[icon waiting for match]", "[icon waiting for tournament]" };
			sText += " ";
			sText += kStatusNames[m_eRowStatus[r]];
		}
	}
	if (m_eMode == kModeDiscArena)
	{
		for (int k = 0; k < kNumStatus; k++)
		{
			sText += k ? ", " : "; key: ";
			sText += m_sKeyText[k];
		}
	}
	return sText;
}
