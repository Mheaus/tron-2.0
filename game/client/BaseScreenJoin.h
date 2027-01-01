// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenJoin.h
//
// PURPOSE : Frame of the retail join screens: tabs, Join button and the found servers
//
// ----------------------------------------------------------------------- //

#ifndef __BASE_SCREEN_JOIN_H__
#define __BASE_SCREEN_JOIN_H__

#include "BaseScreen.h"
#include "ServerQueryProtocol.h"
#include <string>
#include <vector>

class CLTGUIFrame;
class CLTGUIButton;
class CLanServerQuery;

struct JoinServer
{
	std::string	sName;
	std::string	sHost;
	uint32		nPort = 0;
	uint32		nPlayers = 0;
	uint32		nMaxPlayers = 0;
	uint32		nPing = 0;
	bool		bPassword = false;
	bool		bDedicated = false;
	uint8		nGameType = 0;
	std::string	sMap;
	// The answer of the host to the server query. Empty until the host answers.
	ServerQuery::Info	info;

	std::string	GetAddress() const;
};

class CBaseScreenJoin : public CBaseScreen
{
public:
	enum Tab
	{
		kTabServerList,
		kTabServerInfo,
		kNumTabs
	};

	CBaseScreenJoin(Tab eTab);
	virtual ~CBaseScreenJoin();

	LTBOOL	Build();
	void	Escape();
	LTBOOL	Render(HSURFACE hDestSurf);
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen);

	// The message box callbacks call these.
	// Asks for the password if the server has one, then joins.
	void	AskPasswordAndJoin(const std::string& sAddress, bool bPassword);
	// An address that the player types does not tell if the server wants a password.
	void	JoinTypedAddress(const std::string& sAddress);
	// The server of a typed address refused the join without a password: asks for it. Returns false for any other join.
	static bool	AskForRefusedPassword();
	void	JoinAddress(const std::string& sAddress, const char* pszPassword = "");

	// Multiplayer menu: Join Internet game or Join LAN game.
	static void	SetInternet(bool bInternet) { s_bInternet = bInternet; }

	static const std::vector<JoinServer>&	GetServers() { return s_Servers; }
	static const JoinServer*	GetSelectedServer();

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

	std::string	RetailText(int nId, bool bHelpId = false);
	void	UseRetailHelp(uint32 nHelpId);
	CLTGUIButton*	CreateRefreshButton(uint32 nCommand, uint32 nHelpId, LTIntPt pos);
	void	UpdateJoinButton();
	// Each refresh locks the button for some seconds. Then a sound plays, and the button works again.
	void	LockRefresh();

	// Fills s_Servers with the LAN servers that answer on nPort. Returns false if the query fails.
	static bool	QueryLANServers(uint16 nPort);
	// Start the server queries. The answers come later: Render calls OnServersChanged.
	static void	StartServerScan(uint16 nPort);
	static void	StartServerQuery(const JoinServer& server);
	static void	StopServerQuery();
	static bool	IsQuerying();
	// The queries have new data, or they end.
	virtual void	OnServersChanged() {}

	static std::vector<JoinServer>	s_Servers;
	static int	s_nSelected;
	// The address of the selected server. A new query keeps the selection with it.
	static std::string	s_sSelectedAddress;
	static void	SelectServer(int nServer);
	static bool	s_bInternet;
	static uint16	s_nScanPort;

private:
	static CLanServerQuery&	GetServerQuery();
	static bool	UpdateServerQuery();
	void	JoinSelected();

	Tab				m_eTab;
	CLTGUITextCtrl*	m_pTabs[kNumTabs];
	CLTGUIFrame*	m_pTabFrame;
	CLTGUIFrame*	m_pBodyFrame;
	CLTGUIButton*	m_pJoin;
	CLTGUIButton*	m_pRefresh = LTNULL;
	float			m_fRefreshEnd = -1.0f;
	std::vector<uint32>	m_RetailHelp;
};

#endif
