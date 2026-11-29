#include "StdAfx.h"
#include "ArchiveBin.h"
#include "PSets.h"
#include "TronPlayerObj.h"
#include "CommandMgr.h"
#include "ParsedMsg.h"
#include "ModelButeMgr.h"
#include "VersionMgr.h"

// The retail ActivateTypes.txt has the HUD text.
#define ARCHIVEBIN_ACTIVATE_TYPE "Open Archivebin"

#define ADD_ARCHIVEBIN_ITEM_PROPS(n) \
	ADD_STRINGPROP(Type##n, "<none>") \
	ADD_STRINGPROP(SubroutineName##n, "<none>") \
	ADD_STRINGPROP(SubroutineBuild##n, "<none>") \
	ADD_STRINGPROP(SubroutineCondition##n, "<none>") \
	ADD_STRINGPROP(ProceduralName##n, "<none>") \
	ADD_LONGINTPROP(PSetNumber##n, 0) \
	ADD_STRINGPROP(PrimitiveName##n, "<none>") \
	ADD_STRINGPROP(EmailName##n, "<none>") \
	ADD_STRINGPROP(CustomCmdName##n, "<none>") \
	ADD_STRINGPROP(CustomCmd##n, "<none>") \
	ADD_REALPROP(Cost##n, 0.0f) \
	ADD_STRINGPROP(OnWithdraw##n, "")

BEGIN_CLASS(ArchiveBin)
	ADD_STRINGPROP(ModelTemplate, "ArchiveBin_1")
	ADD_REALPROP(Radius, 300.0f)
	ADD_BOOLPROP(StartCompressed, LTTRUE)
	ADD_STRINGPROP(OnUseCmd, "")
	ADD_PSETS_PROP(PF_GROUP(2))
	ADD_ARCHIVEBIN_ITEM_PROPS(1)
	ADD_ARCHIVEBIN_ITEM_PROPS(2)
	ADD_ARCHIVEBIN_ITEM_PROPS(3)
	ADD_ARCHIVEBIN_ITEM_PROPS(4)
	ADD_ARCHIVEBIN_ITEM_PROPS(5)
	ADD_ARCHIVEBIN_ITEM_PROPS(6)
END_CLASS_DEFAULT(ArchiveBin, Prop, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(ArchiveBin)
CMDMGR_END_REGISTER_CLASS(ArchiveBin, Prop)

namespace
{
	std::string ReadStringProp(const char* pszName, int nItem)
	{
		char szProp[64];
		sprintf(szProp, "%s%d", pszName, nItem);
		GenericProp genProp;
		if (g_pLTServer->GetPropGeneric(szProp, &genProp) != LT_OK)
			return "";
		if (stricmp(genProp.m_String, "<none>") == 0)
			return "";
		return genProp.m_String;
	}

	void WriteItemString(ILTMessage_Write *pMsg, const std::string &s)
	{
		pMsg->WriteString(s.c_str());
	}

	std::string ReadItemString(ILTMessage_Read *pMsg)
	{
		char szBuf[1024];
		pMsg->ReadString(szBuf, sizeof(szBuf));
		return szBuf;
	}
}

ArchiveBin::ArchiveBin() : Prop()
{
	m_byPSets = 0;
	for (Item &item : m_aItems)
	{
		item.nPSet = 0;
		item.fCost = 0.0f;
		item.bWithdrawn = false;
	}
}

ArchiveBin::~ArchiveBin()
{
}

uint32 ArchiveBin::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = Prop::EngineMessageFn(messageID, pData, fData);
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadArchiveBinProps((ObjectCreateStruct*)pData);
			return dwRet;
		}

		case MID_SAVEOBJECT:
		{
			uint32 dwRet = Prop::EngineMessageFn(messageID, pData, fData);
			Save((ILTMessage_Write*)pData);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = Prop::EngineMessageFn(messageID, pData, fData);
			Load((ILTMessage_Read*)pData);
			return dwRet;
		}

		default: break;
	}

	return Prop::EngineMessageFn(messageID, pData, fData);
}

void ArchiveBin::ReadArchiveBinProps(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;

	std::string sTemplate = "ArchiveBin_1";
	if (g_pLTServer->GetPropGeneric("ModelTemplate", &genProp) == LT_OK && genProp.m_String[0])
		sTemplate = genProp.m_String;

	ModelId eModel = g_pModelButeMgr->GetModelId(sTemplate.c_str());
	if (eModel == eModelIdInvalid)
	{
		g_pLTServer->CPrint("ArchiveBin %s: unknown model template %s.", pStruct->m_Name, sTemplate.c_str());
	}
	else
	{
		SAFE_STRCPY(pStruct->m_Filename, g_pModelButeMgr->GetModelFilename(eModel));
		g_pModelButeMgr->CopySkinFilenames(eModel, 0, (char*)pStruct->m_SkinNames, MAX_CS_FILENAME_LEN + 1);
		g_pModelButeMgr->CopyRenderStyleFilenames(eModel, pStruct);
	}

	if (g_pLTServer->GetPropGeneric("OnUseCmd", &genProp) == LT_OK)
		m_sOnUseCmd = genProp.m_String;

	HANDLE_READ_PSETS_PROPS(m_byPSets);

	for (int i = 0; i < ARCHIVEBIN_MAX_ITEMS; ++i)
	{
		Item &item = m_aItems[i];
		int nItem = i + 1;
		item.sType = ReadStringProp("Type", nItem);
		item.sOnWithdraw = ReadStringProp("OnWithdraw", nItem);
		item.sBuild = ReadStringProp("SubroutineBuild", nItem);
		item.sCondition = ReadStringProp("SubroutineCondition", nItem);
		item.sCustomCmd = ReadStringProp("CustomCmd", nItem);

		if (stricmp(item.sType.c_str(), "Subroutine") == 0)
			item.sName = ReadStringProp("SubroutineName", nItem);
		else if (stricmp(item.sType.c_str(), "Procedural") == 0)
			item.sName = ReadStringProp("ProceduralName", nItem);
		else if (stricmp(item.sType.c_str(), "Primitive") == 0)
			item.sName = ReadStringProp("PrimitiveName", nItem);
		else if (stricmp(item.sType.c_str(), "Email") == 0)
			item.sName = ReadStringProp("EmailName", nItem);
		else if (stricmp(item.sType.c_str(), "Custom") == 0)
			item.sName = ReadStringProp("CustomCmdName", nItem);

		char szProp[32];
		sprintf(szProp, "PSetNumber%d", nItem);
		if (g_pLTServer->GetPropGeneric(szProp, &genProp) == LT_OK)
			item.nPSet = (int)genProp.m_Long;
		sprintf(szProp, "Cost%d", nItem);
		if (g_pLTServer->GetPropGeneric(szProp, &genProp) == LT_OK)
			item.fCost = genProp.m_Float;
	}
}

bool ArchiveBin::Setup()
{
	m_dwFlags |= FLAG_VISIBLE | FLAG_SOLID | FLAG_RAYHIT;
	m_dwUsrFlgs |= USRFLG_CAN_ACTIVATE;
	m_ActivateTypeHandler.SetActivateType(ARCHIVEBIN_ACTIVATE_TYPE);
	return Prop::Setup();
}

bool ArchiveBin::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
		return true;
	}

	return Prop::OnTrigger(hSender, cMsg);
}

void ArchiveBin::HandleActivate(HOBJECT hSender)
{
	CTronPlayerObj* pPlayer = static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer());
	if (!pPlayer)
		return;

	if ((pPlayer->GetPSets() & m_byPSets) != m_byPSets)
	{
		g_pLTServer->CPrint("ArchiveBin %s: the player has permission sets 0x%02x, the bin needs 0x%02x. Use is refused.",
			GetObjectName(m_hObject), pPlayer->GetPSets(), m_byPSets);
		return;
	}

	if (!m_sOnUseCmd.empty() && g_pCmdMgr->IsValidCmd(m_sOnUseCmd.c_str()))
		g_pCmdMgr->Process(m_sOnUseCmd.c_str(), m_hObject, hSender);

	// The retail bin opens a menu to choose the items. This port has no such menu yet,
	// so one use downloads each item that the player has the energy for.
	g_pLTServer->CPrint("ArchiveBin %s: no download menu in this port. The bin gives each item that the player can pay for.",
		GetObjectName(m_hObject));

	for (int i = 0; i < ARCHIVEBIN_MAX_ITEMS; ++i)
	{
		Item &item = m_aItems[i];
		if (item.sType.empty() || item.bWithdrawn)
			continue;

		CDestructible* pDamage = pPlayer->GetDestructible();
		if (pDamage->GetEnergy() < item.fCost)
		{
			g_pLTServer->CPrint("ArchiveBin %s: item %d (%s) costs %.0f energy, the player has %.0f.",
				GetObjectName(m_hObject), i + 1, item.sType.c_str(), item.fCost, pDamage->GetEnergy());
			continue;
		}

		if (!GiveItem(item, pPlayer->m_hObject))
			continue;

		pDamage->SetEnergy(pDamage->GetEnergy() - item.fCost);
		item.bWithdrawn = true;
		g_pLTServer->CPrint("ArchiveBin %s: gave item %d (%s %s) for %.0f energy.",
			GetObjectName(m_hObject), i + 1, item.sType.c_str(), item.sName.c_str(), item.fCost);

		if (!item.sOnWithdraw.empty() && g_pCmdMgr->IsValidCmd(item.sOnWithdraw.c_str()))
			g_pCmdMgr->Process(item.sOnWithdraw.c_str(), m_hObject, hSender);
	}
}

bool ArchiveBin::GiveItem(Item &item, HOBJECT hPlayer)
{
	char szMsg[256];
	const char* pszType = item.sType.c_str();

	if (stricmp(pszType, "Permission Set") == 0)
		sprintf(szMsg, "ACQUIREPSET %d", item.nPSet);
	else if (stricmp(pszType, "Subroutine") == 0)
		sprintf(szMsg, "ACQUIRESUB %s %s %s", item.sName.c_str(), item.sBuild.c_str(), item.sCondition.c_str());
	else if (stricmp(pszType, "Procedural") == 0)
		sprintf(szMsg, "ACQUIREPROC %s", item.sName.c_str());
	else if (stricmp(pszType, "Primitive") == 0)
		sprintf(szMsg, "ACQUIREPRIM %s", item.sName.c_str());
	else if (stricmp(pszType, "Email") == 0)
		sprintf(szMsg, "ACQUIRENOTE %s", item.sName.c_str());
	else if (stricmp(pszType, "Custom") == 0)
	{
		if (!item.sCustomCmd.empty() && g_pCmdMgr->IsValidCmd(item.sCustomCmd.c_str()))
			g_pCmdMgr->Process(item.sCustomCmd.c_str(), m_hObject, hPlayer);
		return true;
	}
	else
	{
		g_pLTServer->CPrint("ArchiveBin %s: item type %s is not supported. The item stays in the bin.",
			GetObjectName(m_hObject), pszType);
		return false;
	}

	SendTriggerMsgToObject(this, hPlayer, LTFALSE, szMsg);
	return true;
}

void ArchiveBin::Save(ILTMessage_Write *pMsg)
{
	WriteItemString(pMsg, m_sOnUseCmd);
	pMsg->Writeuint8(m_byPSets);
	for (const Item &item : m_aItems)
	{
		WriteItemString(pMsg, item.sType);
		WriteItemString(pMsg, item.sName);
		WriteItemString(pMsg, item.sBuild);
		WriteItemString(pMsg, item.sCondition);
		WriteItemString(pMsg, item.sCustomCmd);
		WriteItemString(pMsg, item.sOnWithdraw);
		pMsg->Writeint32(item.nPSet);
		pMsg->Writefloat(item.fCost);
		pMsg->Writebool(item.bWithdrawn);
	}
}

void ArchiveBin::Load(ILTMessage_Read *pMsg)
{
	m_sOnUseCmd = ReadItemString(pMsg);
	m_byPSets = pMsg->Readuint8();
	for (Item &item : m_aItems)
	{
		item.sType = ReadItemString(pMsg);
		item.sName = ReadItemString(pMsg);
		item.sBuild = ReadItemString(pMsg);
		item.sCondition = ReadItemString(pMsg);
		item.sCustomCmd = ReadItemString(pMsg);
		item.sOnWithdraw = ReadItemString(pMsg);
		item.nPSet = pMsg->Readint32();
		item.fCost = pMsg->Readfloat();
		item.bWithdrawn = pMsg->Readbool();

		// Older saves have no subroutine inventory in the client data, so the player lost
		// these subroutines. The bin offers them again.
		if (item.bWithdrawn && stricmp(item.sType.c_str(), "Subroutine") == 0 &&
			g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronSubroutines)
		{
			// The player paid for it once, so the second download is free.
			item.bWithdrawn = false;
			item.fCost = 0.0f;
			g_pLTServer->CPrint("ArchiveBin %s: the save is older than the subroutine inventory. The bin offers %s again, at no cost.",
				GetObjectName(m_hObject), item.sName.c_str());
		}
	}
}
