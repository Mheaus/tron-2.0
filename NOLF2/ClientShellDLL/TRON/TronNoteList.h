// ----------------------------------------------------------------------- //
//
// MODULE  : TronNoteList.h
//
// PURPOSE : The emails, build notes and help files that the player has
//
// ----------------------------------------------------------------------- //

#ifndef __TRON_NOTE_LIST_H__
#define __TRON_NOTE_LIST_H__

#include "GameButeMgr.h"
#include <string>
#include <vector>

// The notes of the retail Attributes\Inventory.txt ([Note<n>]).
// Type 0 is an email, type 1 is a build note, and a higher type is a help file.
// The type is also the PopupItem that shows the note.
class CTronNoteList : public CGameButeMgr
{
public:
	enum
	{
		kTypeEmail		= 0,
		kTypeBuildNote	= 1,
		kTypeFirstHelp	= 2,
	};

	struct Note
	{
		std::string	sName;
		int			nType;
		int			nTextId;
		std::string	sImage;
	};

	LTBOOL		Init(const char* szAttributeFile = "Attributes\\Inventory.txt") override;

	// Adds a note by its name, once. Returns false for an unknown name.
	bool		Add(const char* pszName);
	void		Clear() { m_aAcquired.clear(); }

	uint32		GetCount() const { return (uint32)m_aAcquired.size(); }
	const Note*	Get(uint32 nIndex) const;

	void		Save(ILTMessage_Write *pMsg);
	void		Load(ILTMessage_Read *pMsg);

private:
	int			Find(const char* pszName) const;

	std::vector<Note>	m_aNotes;
	std::vector<int>	m_aAcquired;	// indices into m_aNotes, in the order the player got them
};

#endif
