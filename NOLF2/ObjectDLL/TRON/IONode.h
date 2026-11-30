// IONode: a Tron I/O node. A ping makes the node usable. Use sends the node command.

#ifndef __IONODE_H__
#define __IONODE_H__

#include "PropType.h"
#include <string>

class IONode : public PropType
{
	public :

		IONode();
		virtual ~IONode();

		// Turns the ping on or off for each node that has this ping name.
		// Returns the number of nodes that have the ping name.
		static int SetPing(const char* pszPingName, bool bOn);

		// The player command "IOCAM <on/off> [Location] [Target]".
		// With a location, the client shows the view from that object in the I/O node HUD.
		static void SendIOCamera(HCLIENT hClient, const CParsedMsg &cMsg);

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		bool	Setup();

	private :

		void	ReadIONodeProps();
		void	HandleActivate(HOBJECT hSender);
		void	Engage(HOBJECT hEngager);
		void	Close();
		void	Update();
		void	UpdateCanActivate();
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		std::string	m_sPingName;
		std::string	m_sTriggerCommand;
		uint8		m_byPSets;
		bool		m_bPinged;

		// Not saved: a load during the node dialogue leaves the node closed.
		bool		m_bEngaged;
		LTObjRef	m_hEngager;
		LTVector	m_vEngagerPos;
		float		m_fWatchTime;
};

#endif // __IONODE_H__
