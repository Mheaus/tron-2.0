// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenTeamSelect.h
//
// PURPOSE : Team choice of Disc Arena, Disc Tournament and Light Cycles
//
// ----------------------------------------------------------------------- //

// Retail CScreenTeamSelect (CSHELL vtable 0x101ec9ac, layout [TeamSelect]).

#ifndef __SCREEN_TEAM_SELECT_H__
#define __SCREEN_TEAM_SELECT_H__

#include "BaseScreen.h"
#include <string>

class CScreenTeamSelect : public CBaseScreen
{
public:
	CScreenTeamSelect();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);
	LTBOOL	Render(HSURFACE hDestSurf);
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char* buffer, int bufLen);

	// The team that a command chooses, or -1.
	int		GetTeamOfCommand(uint32 dwCommand) const;

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

private:
	enum
	{
		kMaxTeamRows = 16,
		kMaxSpectatorRows = 16,
	};

	std::string			RetailText(int nId) const;
	uint32				LayoutColor(const char* szColor, const char* szAlpha) const;
	CLTGUIColumnCtrl*	AddRow(uint32 dwCommand, int nHelpId, LTIntPt pos, uint8 nFontSize, uint32 nColor);
	void				SetHeaders();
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

#endif // __SCREEN_TEAM_SELECT_H__
