// ----------------------------------------------------------------------- //
//
// MODULE  : ConsoleVarRampMgr.h
//
// PURPOSE : The client part of the retail RAMPCONSOLEVAR and SINCONSOLEVAR
//           player commands: it changes console variables over time.
//
// ----------------------------------------------------------------------- //

#ifndef __CONSOLE_VAR_RAMP_MGR_H__
#define __CONSOLE_VAR_RAMP_MGR_H__

#include "ClientServerShared.h"
#include <string>
#include <vector>

class CConsoleVarRampMgr
{
public:
	void	HandleMsg(ILTMessage_Read *pMsg);
	void	Update();
	void	Clear() { m_Ramps.clear(); }

	void	Save(ILTMessage_Write *pMsg, SaveDataState eSaveDataState);
	void	Load(ILTMessage_Read *pMsg);

	// Writes autoexec.cfg with the values of the player, not with those of the level.
	void	WriteConfigFile();
	// At the end of the program, before the engine writes autoexec.cfg.
	void	GiveBackPlayerValues();

private:
	// A variable that a level changed.
	struct Changed
	{
		std::string	sVar;
		std::string	sPlayerValue;
		float		fLevelValue;
	};

	struct Ramp
	{
		std::string	sVar;
		bool		bSin;
		bool		bDone;
		float		fPeriod;
		float		fTime;
		// Ramp: the value goes from fStart to fEnd in fPeriod, then stays.
		float		fStart;
		float		fEnd;
		// Sin: the value is fCenter + fAmplitude * sin(2 pi fTime / fPeriod).
		float		fCenter;
		float		fAmplitude;
		float		fRevertValue;
	};

	void	Add(const Ramp &ramp);
	void	Stop(const char *pszVar, bool bRevert);
	bool	GetVar(const char *pszVar, float &fValue) const;
	void	SetVar(const char *pszVar, float fValue);

	std::vector<Ramp>		m_Ramps;
	std::vector<Changed>	m_Changed;
};

#endif
