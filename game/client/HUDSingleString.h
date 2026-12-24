// ----------------------------------------------------------------------- //
//
// MODULE  : HUDSingleString.h
//
// PURPOSE : The status line of the multiplayer team games (retail CHUDSingleString)
//
// ----------------------------------------------------------------------- //

// Retail CHUDSingleString: vtable CSHELL 0x101eb234, Update 0x1003cad0, UpdateLayout 0x1003cc40 (layout [SingleString]).
// The item draws the CRES string that the interface manager keeps at +0x28bc4 (chosen in 0x100a6720).

#ifndef __HUD_SINGLE_STRING_H__
#define __HUD_SINGLE_STRING_H__

#include "HUDItem.h"
#include "ltguitextitemctrl.h"
#include <string>

class CHUDSingleString : public CHUDItem
{
public:
	CHUDSingleString();

	LTBOOL	Init();
	void	Term();
	void	Render();
	void	Update();
	void	UpdateLayout();

	int			GetStringId() const { return m_nStringId; }
	std::string	GetText() const { return m_sText; }

private:
	int		ChooseString() const;
	void	PlaceText();

	CLTGUITextCtrl	m_Text;
	std::string		m_sText;
	int				m_nStringId;
	bool			m_bDiscPosition;
	float			m_fScale;
	bool			m_bInited;
};

#endif
