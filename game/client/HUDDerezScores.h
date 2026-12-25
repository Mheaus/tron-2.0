// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDerezScores.h
//
// PURPOSE : Score board of the Tron multiplayer games (retail CHUDDeathmatchScores)
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_DEREZ_SCORES_H__
#define __HUD_DEREZ_SCORES_H__

#include "HUDScores.h"
#include "TronTeamRecord.h"

// The retail board reads the [DiscScores] layout and has four columns: derezzes, player, ping
// and rounds won. The NOLF2 board of CHUDScores reads column keys that the retail layout does not have.
// In game type 7, the board has the columns and the team rows of the retail light cycle board (CSHELL 0x100386c0, 0x10038760).
// In game type 8, the board has the team lines of the retail Team Derez board (CSHELL 0x1003de10).
// In game types 5 and 6, the board has the team and status columns of retail CHUDDiscScores (CSHELL 0x1002a050).
class CHUDDerezScores : public CHUDScores
{
public:
	CHUDDerezScores();

	LTBOOL	Init();
	void	Term();
	void	Render();
	void	Update();
	void	UpdateLayout();
	void	Show(bool bDraw, bool bScreen = false);

	enum { kMaxColumns = 7 };
	// Retail CHUDTeamDeathmatchScores has 22 rows (0x1003f1ff), the light cycle board has 24 (0x100380ba).
	enum { kMaxRows = 24 };
	enum Mode { kModeDerez, kModeLightCycles, kModeTeamDerez, kModeDiscArena };
	// Retail CHUDDiscScores Init 0x10029d53..0x10029d91: the status icons of a Disc Arena player.
	enum Status { kStatusPlaying, kStatusWaitMatch, kStatusWaitTournament, kNumStatus, kStatusNone = kNumStatus };

	// The text of the board, one line for each row, for the test bot.
	std::string	GetText();
	bool		IsShown() const { return m_nDraw > 0; }

private:
	void	PlaceControls();
	void	BuildColumns(Mode eMode);
	int		FillTeamRows();
	int		FillCycleRows();
	void	SetCycleRow(int nRow, const std::string& sName, const TronCycleRecord& scores, const std::string& sPing, bool bDerezzed, int nNameIndent = 0);
	void	RenderRowBackgrounds();
	int		FillDiscRows();
	void	PlaceStatusIcon(int nRow, Status eStatus);
	void	PlaceKey();

	CLTGUIFrame			m_Background;
	CLTGUIFrame			m_Border;
	CLTGUIColumnCtrl	m_DerezHeader;
	CLTGUIColumnCtrl	m_Rows[kMaxRows];
	uint16				m_nColumnWidth[kMaxColumns];
	int					m_nNumColumns;
	Mode				m_eMode;
	uint16				m_nWidth;
	uint8				m_nBorderSize;
	uint32				m_nRowTextColor;
	uint32				m_nLocalTextColor;
	bool				m_bDerezInited;
	int					m_nRowsShown;
	int					m_nRowGaps;
	HTEXTURE			m_hStatus[kNumStatus];
	LT_POLYFT4			m_StatusIcon[kMaxRows];
	Status				m_eRowStatus[kMaxRows];
	LT_POLYFT4			m_KeyIcon[kNumStatus];
	CLTGUITextCtrl		m_KeyText[kNumStatus];
	std::string			m_sKeyText[kNumStatus];
};

#endif
