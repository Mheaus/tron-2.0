#include "StdAfx.h"
#include "IONode.h"
#include "PSets.h"
#include "TronPlayerObj.h"
#include "CommandMgr.h"
#include "ParsedMsg.h"
#include <algorithm>
#include <vector>

// The retail PropTypes.txt has the I/O node model. The retail ActivateTypes.txt has the HUD text.
#define IONODE_PROP_TYPE		"IONode_prop"
#define IONODE_ACTIVATE_TYPE	"Engage IONode"

BEGIN_CLASS(IONode)
	ADD_STRINGPROP(PingName, "")
	ADD_STRINGPROP(TriggerCommand, "")
	ADD_PSETS_PROP(PF_GROUP(2))
END_CLASS_DEFAULT(IONode, PropType, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(IONode)
CMDMGR_END_REGISTER_CLASS(IONode, PropType)

namespace
{
	std::vector<IONode*> s_aNodes;
}

IONode::IONode() : PropType()
{
	m_sPropType = IONODE_PROP_TYPE;
	m_byPSets = 0;
	m_bPinged = false;
	s_aNodes.push_back(this);
}

IONode::~IONode()
{
	s_aNodes.erase(std::remove(s_aNodes.begin(), s_aNodes.end(), this), s_aNodes.end());
}

int IONode::SetPing(const char* pszPingName, bool bOn)
{
	int nNodes = 0;
	for (IONode* pNode : s_aNodes)
	{
		if (stricmp(pNode->m_sPingName.c_str(), pszPingName) != 0)
			continue;
		pNode->m_bPinged = bOn;
		pNode->UpdateCanActivate();
		++nNodes;
	}
	return nNodes;
}

uint32 IONode::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadIONodeProps();
			break;
		}

		case MID_SAVEOBJECT:
		{
			uint32 dwRet = PropType::EngineMessageFn(messageID, pData, fData);
			Save((ILTMessage_Write*)pData);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = PropType::EngineMessageFn(messageID, pData, fData);
			Load((ILTMessage_Read*)pData);
			return dwRet;
		}

		default: break;
	}

	return PropType::EngineMessageFn(messageID, pData, fData);
}

void IONode::ReadIONodeProps()
{
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("PingName", &genProp) == LT_OK)
		m_sPingName = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("TriggerCommand", &genProp) == LT_OK)
		m_sTriggerCommand = genProp.m_String;
	HANDLE_READ_PSETS_PROPS(m_byPSets);
}

bool IONode::Setup()
{
	m_ActivateTypeHandler.SetActivateType(IONODE_ACTIVATE_TYPE);
	if (!PropType::Setup())
		return false;
	UpdateCanActivate();
	return true;
}

void IONode::UpdateCanActivate()
{
	if (!m_hObject)
		return;
	// As retail, the user flags also carry the permission sets of the node and the ring flag,
	// so the reticle shows the permission ring on the node.
	const uint32 dwMask = USRFLG_CAN_ACTIVATE | (0xffu << 13) | USRFLG_PSET_RING;
	uint32 dwFlags = ((uint32)m_byPSets << 13) | USRFLG_PSET_RING;
	if (m_bPinged)
		dwFlags |= USRFLG_CAN_ACTIVATE;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, dwFlags, dwMask);
}

bool IONode::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
		return true;
	}

	return PropType::OnTrigger(hSender, cMsg);
}

void IONode::HandleActivate(HOBJECT hSender)
{
	if (!m_bPinged)
	{
		g_pLTServer->CPrint("IONode %s: no active ping %s. Use is ignored.", GetObjectName(m_hObject), m_sPingName.c_str());
		return;
	}

	CTronPlayerObj* pPlayer = static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer());
	if (!pPlayer)
		return;

	if ((pPlayer->GetPSets() & m_byPSets) != m_byPSets)
	{
		g_pLTServer->CPrint("IONode %s: the player has permission sets 0x%02x, the node needs 0x%02x. Use is refused.",
			GetObjectName(m_hObject), pPlayer->GetPSets(), m_byPSets);
		return;
	}

	g_pLTServer->CPrint("IONode %s: engaged for ping %s.", GetObjectName(m_hObject), m_sPingName.c_str());
	if (!m_sTriggerCommand.empty() && g_pCmdMgr->IsValidCmd(m_sTriggerCommand.c_str()))
		g_pCmdMgr->Process(m_sTriggerCommand.c_str(), m_hObject, hSender);
}

void IONode::Save(ILTMessage_Write *pMsg)
{
	pMsg->WriteString(m_sPingName.c_str());
	pMsg->WriteString(m_sTriggerCommand.c_str());
	pMsg->Writeuint8(m_byPSets);
	pMsg->Writebool(m_bPinged);
}

void IONode::Load(ILTMessage_Read *pMsg)
{
	char szBuf[1024];
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sPingName = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sTriggerCommand = szBuf;
	m_byPSets = pMsg->Readuint8();
	m_bPinged = pMsg->Readbool();
	UpdateCanActivate();
}
