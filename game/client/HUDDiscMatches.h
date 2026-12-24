// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDiscMatches.h
//
// PURPOSE : The match list of Disc Arena and Disc Tournament (retail CHUDDiscMatches)
//
// ----------------------------------------------------------------------- //

// Retail CHUDDiscMatches: vtable CSHELL 0x101eadd4, Init 0x100281b0, Render 0x10028340, Update 0x10028970,
// UpdateLayout 0x10029320 (layout [DiscMatches]). The list shows while the ToggleMatches key (command 162) is held.

#ifndef __HUD_DISC_MATCHES_H__
#define __HUD_DISC_MATCHES_H__

#include "HUDItem.h"
#include "ltguicolumnctrl.h"
#include "ltguiframe.h"
#include <string>

class CHUDDiscMatches : public CHUDItem
{
public:
	CHUDDiscMatches();

	LTBOOL	Init();
	void	Term();
	void	Render();
	void	Update();
	void	UpdateLayout();

	// The test bot holds the list open without the key.
	void		SetForced(bool bForced) { m_bForced = bForced; }
	bool		IsShown() const { return m_bShown; }
	std::string	GetText();

	// Retail: four match rows (+0x164c, stride 0x5b0), six score circles for each match (+0x2d18).
	enum { kMaxMatches = 4, kMaxCircles = 3 };

private:
	void	PlaceControls();
	void	FillRows();
	void	PlaceCircles(int nRow, int nSide, int nPoints, int nScore);

	CLTGUIFrame			m_Frame;
	CLTGUIColumnCtrl	m_TimeHeader;
	CLTGUIColumnCtrl	m_TimeValues;
	CLTGUIColumnCtrl	m_MatchHeader;
	CLTGUIColumnCtrl	m_Rows[kMaxMatches];
	LT_POLYF4			m_NameBack[kMaxMatches][2];
	LT_POLYFT4			m_Circles[kMaxMatches][2][kMaxCircles];
	bool				m_bCircleShown[kMaxMatches][2][kMaxCircles];
	bool				m_bCircleFull[kMaxMatches][2][kMaxCircles];
	HTEXTURE			m_hEmpty;
	HTEXTURE			m_hFull;
	LTIntPt				m_BasePos;
	uint8				m_nFontSize;
	uint32				m_nTextColor;
	float				m_fScale;
	int					m_nRowsShown;
	bool				m_bTournament;
	bool				m_bShown;
	bool				m_bForced;
	bool				m_bInited;
};

#endif
