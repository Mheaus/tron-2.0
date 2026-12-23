// Arena: one arena of a retail Disc Arena world (ClassDef 0x102d7938 of the gamep5 OBJECT.LTO, parent GameBase).
// The Disc Arena mission manager sends the commands of an arena at the events of its matches.
#ifndef __ARENA_H__
#define __ARENA_H__

#include "GameBase.h"
#include <string>
#include <vector>

LINKTO_MODULE( Arena );

class Arena : public GameBase
{
	public :

		enum Event
		{
			kEventPlayerSpawn,
			kEventPlayerDeath,
			kEventMatchStart,
			kEventMatchEnd,
			kEventPointStart,
			kEventPointEnd,
			kNumEvents,
		};

		Arena();
		~Arena();

		uint8	GetArena() const { return m_nArena; }
		void	SendEventCommand(Event eEvent);

		static Arena* FindArena(uint8 nArena);
		static const std::vector<Arena*>& GetArenas() { return s_lstArenas; }

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);

	private :

		void	ReadProp();

		uint8		m_nArena;
		std::string	m_sCommand[kNumEvents];

		static std::vector<Arena*> s_lstArenas;
};

#endif // __ARENA_H__
