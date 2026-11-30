// ----------------------------------------------------------------------- //
//
// MODULE  : TronNoteList.cpp
//
// PURPOSE : The emails, build notes and help files that the player has
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronNoteList.h"

LTBOOL CTronNoteList::Init(const char* szAttributeFile)
{
	m_aNotes.clear();
	m_aAcquired.clear();
	if (!Parse(szAttributeFile))
	{
		g_pLTClient->CPrint("CTronNoteList: cannot read %s. The Help Files and Emails menus stay empty.", szAttributeFile);
		return LTFALSE;
	}

	char szTag[32];
	char szBuf[128];
	for (int i = 0; ; ++i)
	{
		sprintf(szTag, "Note%d", i);
		if (!m_buteMgr.Exist(szTag))
			break;

		Note note;
		szBuf[0] = 0;
		m_buteMgr.GetString(szTag, "Name", "", szBuf, sizeof(szBuf));
		note.sName = szBuf;
		note.nType = m_buteMgr.GetInt(szTag, "Type", kTypeFirstHelp);
		note.nTextId = m_buteMgr.GetInt(szTag, "TextId", 0);
		szBuf[0] = 0;
		m_buteMgr.GetString(szTag, "Image", "", szBuf, sizeof(szBuf));
		note.sImage = szBuf;
		m_aNotes.push_back(note);
	}
	m_buteMgr.Term();
	return LTTRUE;
}

int CTronNoteList::Find(const char* pszName) const
{
	for (size_t i = 0; i < m_aNotes.size(); ++i)
	{
		if (stricmp(m_aNotes[i].sName.c_str(), pszName) == 0)
			return (int)i;
	}
	return -1;
}

const CTronNoteList::Note* CTronNoteList::FindNote(const char* pszName) const
{
	int nIndex = Find(pszName);
	return nIndex < 0 ? LTNULL : &m_aNotes[nIndex];
}

const CTronNoteList::Note* CTronNoteList::Add(const char* pszName, bool* pbNew)
{
	if (pbNew)
		*pbNew = false;
	int nIndex = Find(pszName);
	if (nIndex < 0)
	{
		g_pLTClient->CPrint("CTronNoteList: unknown note %s.", pszName);
		return LTNULL;
	}
	for (int nHave : m_aAcquired)
	{
		if (nHave == nIndex)
			return &m_aNotes[nIndex];
	}
	m_aAcquired.push_back(nIndex);
	if (pbNew)
		*pbNew = true;
	return &m_aNotes[nIndex];
}

const CTronNoteList::Note* CTronNoteList::Get(uint32 nIndex) const
{
	if (nIndex >= m_aAcquired.size())
		return LTNULL;
	return &m_aNotes[m_aAcquired[nIndex]];
}

void CTronNoteList::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writeuint16((uint16)m_aAcquired.size());
	for (int nIndex : m_aAcquired)
		pMsg->WriteString(m_aNotes[nIndex].sName.c_str());
}

void CTronNoteList::Load(ILTMessage_Read *pMsg)
{
	m_aAcquired.clear();
	uint16 nCount = pMsg->Readuint16();
	char szName[128];
	for (uint16 i = 0; i < nCount; ++i)
	{
		pMsg->ReadString(szName, sizeof(szName));
		Add(szName);
	}
}
