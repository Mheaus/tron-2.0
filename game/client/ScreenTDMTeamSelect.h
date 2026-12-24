// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenTDMTeamSelect.h
//
// PURPOSE : Team choice of Team Derez
//
// ----------------------------------------------------------------------- //

// Retail CScreenTDMTeamSelect (CSHELL vtable 0x101ec914, layout [TDMTeamSelect], screen 41).

#ifndef __SCREEN_TDM_TEAM_SELECT_H__
#define __SCREEN_TDM_TEAM_SELECT_H__

#include "BaseScreen.h"
#include <string>

class CScreenTDMTeamSelect : public CBaseScreen
{
public:
	CScreenTDMTeamSelect();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);
	LTBOOL	Render(HSURFACE hDestSurf);
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char* buffer, int bufLen);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

private:
	enum
	{
		// Retail has 22 rows, but its command 0x433 + 20 is the spectator command 0x447.
		kMaxTeamRows = 20,
		kMaxSpectatorRows = 16,
	};

	std::string			RetailText(int nId) const;
	uint32				LayoutColor(const char* szColor, const char* szAlpha) const;
	CLTGUIColumnCtrl*	AddRow(uint32 dwCommand, int nHelpId, LTIntPt pos, uint8 nFontSize, uint32 nColor);
	int					AddTeamLines(int nRow, int nTeam, int nLocalTeam);
	void				Refresh();
	void				SendTeam(int nTeam);

	CLTGUIColumnCtrl*	m_pTeamHeader;
	CLTGUIColumnCtrl*	m_pTeamRows[kMaxTeamRows];
	int					m_nRowTeam[kMaxTeamRows];
	CLTGUIColumnCtrl*	m_pSpectatorHeader;
	CLTGUIColumnCtrl*	m_pSpectatorRows[kMaxSpectatorRows];
	uint32				m_nRevision;
	uint32				m_nTextColor;
	uint32				m_nPlayerTextColor;
};

#endif // __SCREEN_TDM_TEAM_SELECT_H__
