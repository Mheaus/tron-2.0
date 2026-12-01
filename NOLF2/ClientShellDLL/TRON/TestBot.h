#ifndef __TEST_BOT_H__
#define __TEST_BOT_H__

#include "ltbasetypes.h"
#include <deque>
#include <map>
#include <string>
#include <vector>

// Test tool: LT_TESTBOT=<file> turns on a bot that plays the player for test agents. It is off by default.
// The bot reads command lines from the file (the same rename-then-read pattern as LT_DEBUG_INPUTFILE), runs
// them one after the other, and writes one result line per command to <file>.log. It drives the player with
// the game commands (forward, jump, fire, activate...) and the view angles, so the normal movement, weapon
// and activation code runs. docs/macos.md lists the commands.
class CTestBot
{
	public :

		static CTestBot&	Instance();
		static bool			IsEnabled();

		// Called at the start of each client frame, before the interface and the player update.
		void	Update();
		void	OnMessage(ILTMessage_Read* pMsg);

		bool	IsHeld(int nCommand) const;

	private :

		CTestBot();

		enum Status { kRunning, kOk, kFail };

		struct Reply
		{
			bool		bDone;
			bool		bOk;
			HOBJECT		hObject;
			std::string	sText;
			double		fSent;
		};

		// Walks the player along a path: the AI volume path of the server, or a straight line.
		struct Mover
		{
			enum State { kIdle, kWaitPath, kMoving, kArrived, kFailed };
			State		eState;
			std::vector<LTVector>	aPoints;
			size_t		nNext;
			LTVector	vGoal;
			LTVector	vFrom;
			float		fRadius;
			bool		bDirect;
			bool		bWalk;
			bool		bFloorGoal;	// the goal is a floor point: a higher goal is a climb
			uint32		nRequest;
			float		fCheckTime;
			float		fCheckDist;
			int			nStuck;
			float		fActionUntil;
			int			nAction;
			int			nReplans;
			std::string	sNote;
		};

		struct Command
		{
			std::string	sId;
			std::string	sLine;
			std::string	sVerb;
			std::string	sRest;
			std::vector<std::string>	aArgs;
			float		fStart;
			float		fTimeout;
			int			nStage;
			float		fStageTime;
			uint32		nRequest;
			HOBJECT		hTarget;
			std::string	sTarget;
			LTVector	vTarget;
			LTVector	vDims;
			LTVector	vAim;
			bool		bTarget;
			float		fValue;
			int			nValue;
			std::string	sValue;
			size_t		nMsgSeen;
			Mover		move;
		};

		struct LevelMsg
		{
			std::string	sSender;
			std::string	sTargets;
			std::string	sMsg;
		};

		void	ReadCommandFile();
		void	AddCommand(const std::string& sLine);
		void	StartCommand(Command& cmd);
		Status	UpdateCommand(Command& cmd, std::string& sResult);
		void	FinishCommand(Status eStatus, const std::string& sResult);
		void	ApplyControls();
		void	ReleaseAll();

		void	Log(const std::string& sId, const char* szStatus, const std::string& sText);
		void	WriteStatus(bool bForce);
		std::string	DescribeClient();

		uint32	SendRequest(const std::string& sRequest);
		const Reply*	GetReply(uint32 nId);

		void	Hold(int nCommand) { m_abHeld[nCommand] = true; }
		void	SetView(float fYaw, float fPitch);
		void	AimAt(const LTVector& vPoint);

		void	StartMove(Mover& move, const LTVector& vGoal, float fRadius, bool bDirect, bool bWalk, bool bFloorGoal);
		Mover::State	UpdateMove(Mover& move);

		bool	IsPlaying() const;
		bool	GetPlayerPos(LTVector& vPos, LTVector& vDims) const;
		LTVector	GetEyePos() const;
		bool	HasLineOfSight(const LTVector& vFrom, const LTVector& vTo, HOBJECT hTarget) const;
		HOBJECT	FindEnemy(float fRadius, int& nHidden, LTVector& vAim) const;
		bool	ParseTarget(Command& cmd, size_t nArg);
		Status	ResolveTarget(Command& cmd, std::string& sResult);
		float	Now() const;

		bool	m_bInit;
		std::string	m_sFile;
		std::string	m_sLogFile;
		std::string	m_sStatusFile;
		std::string	m_sStateFile;
		std::deque<Command>	m_Queue;
		Command		m_Current;
		bool		m_bCurrent;
		int			m_nNextId;
		std::string	m_sLastResult;
		double		m_fNextStatus;

		uint32		m_nNextRequest;
		std::map<uint32, Reply>	m_Replies;
		std::vector<LevelMsg>	m_LevelMsgs;

		enum { kMaxCommands = 256 };
		bool		m_abHeld[kMaxCommands];
		bool		m_abWasHeld[kMaxCommands];
		bool		m_bFireLatched;
		bool		m_bSetView;
		float		m_fYaw;
		float		m_fPitch;
};

#endif
