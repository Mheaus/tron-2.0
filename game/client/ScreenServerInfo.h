// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenServerInfo.h
//
// PURPOSE : Server Info tab of the retail join screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_SERVER_INFO_H__
#define __SCREEN_SERVER_INFO_H__

#include "BaseScreenJoin.h"

class CScreenServerInfo : public CBaseScreenJoin
{
public:
	static const int	kMaxOptions = 11;

	CScreenServerInfo();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	OnServersChanged();

private:
	enum Row
	{
		kRowName,
		kRowMap,
		kRowLocked,
		kRowDedicated,
		kRowGameType,
		kNumRows
	};

	void	ShowServer();
	std::string	GetOptionText(const ServerQuery::Info& info, int nRetailType, int nOption);

	CLTGUITextCtrl*		m_pNoServer;
	CLTGUIColumnCtrl*	m_pPlayersHeader;
	CLTGUIListCtrl*		m_pPlayers;
	CLTGUIColumnCtrl*	m_pRows[kNumRows];
	CLTGUIColumnCtrl*	m_pOptions[kMaxOptions];
};

#endif
