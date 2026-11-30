// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalRezIn.h
//
// PURPOSE : The Tron AI goal that plays the rez-in animation of a new AI.
//
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_REZIN_H__
#define __AIGOAL_REZIN_H__

#include "AIGoalAbstract.h"

class CAIGoalRezIn : public CAIGoalAbstract
{
	typedef CAIGoalAbstract super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalRezIn, kGoal_RezIn);

		CAIGoalRezIn( );
		~CAIGoalRezIn( );

		virtual void	Save(ILTMessage_Write *pMsg);
		virtual void	Load(ILTMessage_Read *pMsg);

		virtual void	ActivateGoal();
		virtual void	UpdateGoal();

	protected:

		void			StartRezIn();
		void			Finish();

	protected:

		bool			m_bStarted;
		bool			m_bHidAI;
		HSTRING			m_hstrAnim;
};

#endif
