// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalRezIn.cpp
//
// PURPOSE : The Tron AI goal that plays the rez-in animation of a new AI.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIGoalRezIn.h"
#include "AIHumanState.h"
#include "AIGoalMgr.h"
#include "AIHuman.h"
#include "AIUtils.h"
#include "AnimationMgr.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalRezIn, kGoal_RezIn);

// The retail animation files name the rez-in animation of some models only.
// The other models have an animation with this name and a REZINFX key.
static const char* const s_szRezInAnim = "RezIn";

CAIGoalRezIn::CAIGoalRezIn()
{
	m_bStarted = false;
	m_bHidAI = false;
	m_hstrAnim = LTNULL;
}

CAIGoalRezIn::~CAIGoalRezIn()
{
	FREE_HSTRING( m_hstrAnim );
}

void CAIGoalRezIn::Save(ILTMessage_Write *pMsg)
{
	super::Save(pMsg);
	SAVE_BOOL( m_bStarted );
	SAVE_BOOL( m_bHidAI );
}

void CAIGoalRezIn::Load(ILTMessage_Read *pMsg)
{
	super::Load(pMsg);
	LOAD_BOOL( m_bStarted );
	LOAD_BOOL( m_bHidAI );
}

void CAIGoalRezIn::ActivateGoal()
{
	super::ActivateGoal();

	m_pGoalMgr->LockGoal(this);
	m_pAI->SetState( kState_HumanAnimate );
	m_bStarted = false;
	m_bHidAI = false;
}

void CAIGoalRezIn::UpdateGoal()
{
	CAIState* pState = m_pAI->GetState();
	if( pState->GetStateType() != kState_HumanAnimate )
	{
		g_pLTServer->CPrint("AI %s: the RezIn goal lost its animate state. The goal ends.", m_pAI->GetName());
		Finish();
		return;
	}

	switch( pState->GetStateStatus() )
	{
		case kSStat_Initialized:
			if( !m_bStarted )
			{
				StartRezIn();
			}
			break;

		case kSStat_StateComplete:
			Finish();
			break;

		default:
			break;
	}
}

void CAIGoalRezIn::StartRezIn()
{
	m_bStarted = true;

	CAIHumanStateAnimate* pStateAnimate = (CAIHumanStateAnimate*)m_pAI->GetState();

	CAnimationProps animProps;
	animProps.Set( kAPG_Posture, kAP_Stand );
	animProps.Set( kAPG_Action, kAP_RezIn );
	if( m_pAI->GetAnimationContext()->AnimationExists( animProps ) )
	{
		// The retail RezIn animations show the AI with a "CMD MSG <CCharacter> (HIDDEN 0)" key.
		SendTriggerMsgToObject( m_pAI, m_pAI->m_hObject, LTFALSE, "HIDDEN 1" );
		m_bHidAI = true;
		pStateAnimate->SetAnimation( animProps, LTFALSE );
		return;
	}

	if( g_pLTServer->GetAnimIndex( m_pAI->m_hObject, s_szRezInAnim ) != INVALID_ANI )
	{
		// The animate state keeps this string. The goal frees it.
		FREE_HSTRING( m_hstrAnim );
		m_hstrAnim = g_pLTServer->CreateString( s_szRezInAnim );
		pStateAnimate->SetAnimation( m_hstrAnim, LTFALSE );
		return;
	}

	g_pLTServer->CPrint("AI %s: the model has no rez-in animation. Only the rez-in effect plays.", m_pAI->GetName());
	m_pAI->PlayRezInFX();
	Finish();
}

void CAIGoalRezIn::Finish()
{
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags( m_pAI->m_hObject, OFT_Flags, dwFlags );
	if( m_bHidAI && !(dwFlags & FLAG_VISIBLE) )
	{
		g_pLTServer->CPrint("AI %s: the rez-in animation did not show the AI. The goal shows it.", m_pAI->GetName());
		SendTriggerMsgToObject( m_pAI, m_pAI->m_hObject, LTFALSE, "HIDDEN 0" );
	}

	m_pGoalMgr->UnlockGoal(this);
	m_fCurImportance = 0.f;
}
