// ArchiveBin: a Tron archive bin. The player opens it and downloads its items for energy.

#ifndef __ARCHIVEBIN_H__
#define __ARCHIVEBIN_H__

#include "Prop.h"
#include <string>

class CTronPlayerObj;

#define ARCHIVEBIN_MAX_ITEMS 6

class ArchiveBin : public Prop
{
	public :

		ArchiveBin();
		virtual ~ArchiveBin();

		// Handles the choice of the player in the download window (MID_DECISION).
		void	HandleChoose(uint8 nChoice);

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		bool	Setup();

	private :

		struct Item
		{
			std::string	sType;
			std::string	sName;
			std::string	sBuild;
			std::string	sCondition;
			std::string	sCustomCmd;
			std::string	sOnWithdraw;
			int			nPSet;
			float		fCost;
			bool		bWithdrawn;
		};

		void	ReadArchiveBinProps(ObjectCreateStruct *pStruct);
		void	HandleActivate(HOBJECT hSender);
		void	ShowWindow(bool bShow);
		void	Withdraw(int nItem, CTronPlayerObj* pPlayer);
		bool	GiveItem(Item &item, HOBJECT hPlayer);
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		std::string	m_sOnUseCmd;
		uint8		m_byPSets;
		float		m_fRadius;

		// The item index of each row of the open download window. Not saved: a load closes the window.
		int			m_aRowItem[MAX_DECISION_CHOICES];
		int			m_nRows;
		Item		m_aItems[ARCHIVEBIN_MAX_ITEMS];
};

#endif // __ARCHIVEBIN_H__
