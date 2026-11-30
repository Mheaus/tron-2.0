// An item that a Tron level object gives to the player: a subroutine, a procedural, a primitive,
// a permission set, an email, a help file or a custom command. Archive bins and dead characters (by their core
// dump) hold these items. The world properties are Type<n>, SubroutineName<n> and the like.

#ifndef _TRONITEM_H_
#define _TRONITEM_H_

#include <string>
#include <vector>
#include "GameBase.h"

struct TronItem
{
	TronItem() : nPSet(0) {}

	bool IsEmpty() const { return sType.empty(); }

	std::string	sType;
	std::string	sName;
	std::string	sBuild;
	std::string	sCondition;
	std::string	sCustomCmd;
	int			nPSet;
};

typedef std::vector<TronItem> TronItemArray;

// A retail character holds up to three items (Type1 to Type3).
const int kMaxCharacterTronItems = 3;

// Reads the world properties of item <nItem> (1-based) of the object that the engine now reads.
// Retail characters do not read the custom command properties, so bReadCustom is false for them.
TronItem ReadTronItemProps(int nItem, bool bReadCustom);

// Sends the ACQUIRE message of the item to the player. Returns false, with a log line,
// for an item type that the port does not support.
bool GiveTronItem(GameBase* pSender, const TronItem& item, HOBJECT hPlayer);

// The index of a build (Alpha, Beta, Gold) and of a condition (Normal, Infected, Foreign) in the
// item window message. An unknown name gives 0.
uint8 TronItemBuildIndex(const std::string& sBuild);
uint8 TronItemConditionIndex(const std::string& sCondition);

void SaveTronItems(ILTMessage_Write* pMsg, const TronItemArray& aItems);
void LoadTronItems(ILTMessage_Read* pMsg, TronItemArray& aItems);

#endif // _TRONITEM_H_
