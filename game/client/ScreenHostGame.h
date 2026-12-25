// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostGame.h
//
// PURPOSE : Game tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_HOST_GAME_H__
#define __SCREEN_HOST_GAME_H__

#include "BaseScreenHost.h"

#include <string>

class CScreenHostGame : public CBaseScreenHost
{
public:
	enum
	{
		kGroupDiscArena,
		kGroupDiscTournament,
		kGroupDerez,
		kGroupTeamDerez,
		kGroupLightCycles,
		kNumGroups,
		kMaxOptions = 13,
		kNumPowerups = 9
	};

	CScreenHostGame();

	LTBOOL	Build();

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	LoadTab();
	void	SaveTab();

private:
	void	ShowGroup();
	void	ShowTeamNameEdit(int nTeam);

public:
	void	SetTeamName(int nTeam, const char* sName);

private:

	CLTGUICycleCtrl*	m_pGameType;
	uint8				m_nGameType;
	CLTGUICtrl*			m_pControls[kNumGroups][kMaxOptions];
	int					m_nValues[kNumGroups][kMaxOptions];
	LTBOOL				m_bValues[kNumGroups][kMaxOptions];
	uint8				m_nCycleValues[kNumGroups][kMaxOptions];
	CLTGUITextCtrl*		m_pPowerupsButton;
	CLTGUIToggle*		m_pPowerups[kNumPowerups];
	LTBOOL				m_bPowerups[kNumPowerups];
	bool				m_bShowPowerups;
	CLTGUITextCtrl*		m_pTeamSettingsButton;
	CLTGUIColumnCtrl*	m_pTeamNames[2];
	std::string			m_sTeamNames[2];
	CLTGUICycleCtrl*	m_pTeamColors[2];
	uint8				m_nTeamColors[2];
	bool				m_bShowTeamSettings;
};

#endif
