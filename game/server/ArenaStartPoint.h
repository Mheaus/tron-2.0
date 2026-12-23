// ArenaStartPoint: a multiplayer start point of the retail Disc Arena and Derez worlds.
// Retail derives it from GameBase (ClassDef 0x102cde78 of the gamep5 OBJECT.LTO). The port derives it from
// GameStartPoint, so that the player spawn code of the server finds it in the start point list.
#ifndef __ARENA_START_POINT_H__
#define __ARENA_START_POINT_H__

#include "GameStartPoint.h"

LINKTO_MODULE( ArenaStartPoint );

class ArenaStartPoint : public GameStartPoint
{
	public :

		enum Side
		{
			kSideTeam1,
			kSideTeam2,
			kSideSpectator,
		};

		ArenaStartPoint();

		Side	GetSide()		const { return m_eSide; }
		uint8	GetArena()		const { return m_nArena; }

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);

	private :

		void	ReadArenaProps();

		Side	m_eSide;
		uint8	m_nArena;
};

// Removes the start points that do not suit the game type. See ArenaStartPoint.cpp.
void FilterStartPointsByArena(GameStartPoint::StartPointList& lstStartPts, GameType eGameType);

#endif // __ARENA_START_POINT_H__
