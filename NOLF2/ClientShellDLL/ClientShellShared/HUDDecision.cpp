// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDecision.cpp
//
// PURPOSE : Implementation of CHUDDecision to display messages
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //
#include "StdAfx.h"
#include "HUDMgr.h"
#include "HUDDecision.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "PlayerMgr.h"
#include "MsgIDs.h"
#include "ClientUtilities.h"
#include "CMoveMgr.h"
#ifdef _TRONBUILD
#include "../TRON/ArchiveBinItemText.h"
#endif


static const char* szOpenSound = "interface\\snd\\dialogueopen.wav";
static const char* szCloseSound = "interface\\snd\\dialogueClose.wav";

CHUDDecision::CHUDDecision()
{
	m_UpdateFlags = kHUDFrame;
	m_bVisible = LTFALSE;
	for (int i = 0; i < MAX_DECISION_CHOICES; i++)
	{
		m_pText[i] = LTNULL;
	}
	m_hObject = LTNULL;
	m_fRadius = 0.0f;
#ifdef _TRONBUILD
	m_bArchiveBin = false;
	m_nBinWidth = 0;
	for (int i = 0; i < MAX_DECISION_CHOICES; i++)
	{
		m_pBinRow[i] = LTNULL;
	}
#endif
}
	

LTBOOL CHUDDecision::Init()
{
	UpdateLayout();

	return LTTRUE;

}
void CHUDDecision::Term()
{
	m_Dlg.Destroy();
#ifdef _TRONBUILD
	m_BinDlg.Destroy();
#endif
}

void CHUDDecision::Render()
{
	if (!m_bVisible) return;
#ifdef _TRONBUILD
	if (m_bArchiveBin)
	{
		m_BinDlg.Render();
		return;
	}
#endif
	m_Dlg.Render();
}

void CHUDDecision::Update()
{
	// Sanity checks...
	if (!IsVisible()) return;

	if (m_fScale != g_pInterfaceResMgr->GetYRatio())
		ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());

	LTVector vPos;
	g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vPos);
	float fDist = vPos.Dist(m_vObjPos);
	if (m_fRadius > 0.0f && fDist > m_fRadius)
	{
		Hide();
	}


}

void CHUDDecision::Hide()
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(-1);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);

	m_hObject = LTNULL;

	if (m_bVisible)
		g_pClientSoundMgr->PlayInterfaceSound(szCloseSound);
	m_bVisible = LTFALSE;
	


}

void CHUDDecision::Show(ILTMessage_Read *pMsg)
{
	HOBJECT hObj = LTNULL;
	float	fRad = 0.0f;
	uint32  nID[MAX_DECISION_CHOICES];
	memset(nID,0,sizeof(nID));

	LTBOOL bShow = (LTBOOL)pMsg->Readuint8();
	if (bShow)
	{
		LTBOOL bForce = (LTBOOL)pMsg->Readuint8();
		g_pLTClient->CPrint("CHUDDecision::Show() : show");

#ifdef _TRONBUILD
		uint8 nWindow = pMsg->Readuint8();
		bool bArchiveBin = (nWindow == kDecisionWindow_ArchiveBin || nWindow == kDecisionWindow_CoreDump);
		if (bArchiveBin)
		{
			FillArchiveBinWindow(pMsg);
		}
		else
#endif
		//read in the message
		for (int i=0; i < MAX_DECISION_CHOICES; i++)
		{
			nID[i] = pMsg->Readuint32();
		}

		hObj = pMsg->ReadObject();
		fRad = pMsg->Readfloat();

		//if a decision window is open and we get a new one, hide (and abort) the old one.
		//An object that sends its window again only replaces it.
		if (m_bVisible && m_hObject && m_hObject != hObj)
		{
			m_bVisible = LTFALSE; //set here so close soun doesn't play
			Hide();
		}

		g_pLTClient->GetObjectPos(hObj, &m_vObjPos);

		LTVector vPos;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vPos);
		float fDist = vPos.Dist(m_vObjPos);

		m_hObject = hObj;
		m_fRadius = fRad;

		//if we're out of range, bail right away
		if (!bForce && fRad > 0.0f && fDist > fRad)
		{
			g_pLTClient->CPrint("CHUDDecision::Show() : out of range");
			Hide();
			return;
		}

#ifdef _TRONBUILD
		m_bArchiveBin = bArchiveBin;
		if (bArchiveBin)
		{
			if (!m_bVisible)
				g_pClientSoundMgr->PlayInterfaceSound(szOpenSound);
			m_bVisible = LTTRUE;
			return;
		}
#endif

		//fill the new window
		m_Dlg.SetScale(1.0f);
		LTIntPt offset = m_Offset;
		for (int i=0; i < MAX_DECISION_CHOICES; i++)
		{
			char szStr[256] = "";
			if (nID[i])
			{
				LoadString(nID[i],szStr,sizeof(szStr));
			}
			if (strlen(szStr))
			{
				if (m_pText[i])
				{
					m_pText[i]->Show(LTTRUE);
					m_pText[i]->GetColumn(1)->SetString(szStr);
					m_Dlg.SetControlOffset(m_pText[i],offset);
					offset.y += m_pText[i]->GetHeight() + 4;
				}
			}
			else if (m_pText[i])
			{
				m_pText[i]->Show(LTFALSE);
			}
		}

		m_Dlg.SetSize(m_nWidth,(offset.y+m_Offset.y));
		m_Dlg.ApplyPosition(m_fScale, g_pInterfaceResMgr->Get4x3Offset());

		if (!m_bVisible)
			g_pClientSoundMgr->PlayInterfaceSound(szOpenSound);

		m_bVisible = LTTRUE;
	}
	else
	{
		HOBJECT hObject = pMsg->ReadObject();
		if (m_hObject == hObject)
		{
			g_pLTClient->CPrint("CHUDDecision::Show() : hide");
			m_hObject = LTNULL;
			if (m_bVisible)
				g_pClientSoundMgr->PlayInterfaceSound(szCloseSound);
			m_bVisible = LTFALSE;
		}

	}





}

void CHUDDecision::Choose(uint8 nChoice)
{
	m_bVisible = LTFALSE;
	if (!m_hObject) return;

	if (nChoice > MAX_DECISION_CHOICES)
		nChoice = MAX_DECISION_CHOICES;

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(nChoice);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);

	g_pClientSoundMgr->PlayInterfaceSound(szCloseSound);
	m_hObject = LTNULL;
}

 void CHUDDecision::ApplyPosition(float fScale, int nOffset)
{
	m_Dlg.ApplyPosition(fScale, nOffset);
#ifdef _TRONBUILD
	m_BinDlg.ApplyPosition(fScale, nOffset);
#endif
	m_fScale = fScale;
}

void CHUDDecision::UpdateLayout()
{

	const char *pTag = "DecisionWindow";
#ifdef _TRONBUILD
	// Tron levels use window style 0 for dialogue choices, laid out by [DecisionWindow0].
	if (g_pLayoutMgr->Exist("DecisionWindow0"))
		pTag = "DecisionWindow0";
	else
		g_pLTClient->CPrint("CHUDDecision: the layout has no [DecisionWindow0]. Dialogue choices use [DecisionWindow].");
#endif
	m_BasePos = g_pLayoutMgr->GetPoint(pTag,"Pos");

	uint8 nFont = (uint8)g_pLayoutMgr->GetInt(pTag,"Font");
	m_pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_nFontSize = m_nBaseFontSize = (uint8)g_pLayoutMgr->GetInt(pTag,"FontSize");

	uint16 nHeaderWidth = 2 * m_nFontSize;

	m_nWidth = (uint16)g_pLayoutMgr->GetInt(pTag,"Width");

	m_Offset = g_pLayoutMgr->GetPoint(pTag,"TextOffset");
	LTIntPt offset = m_Offset;

	uint16 nTextWidth = (m_nWidth - 2 * offset.x) - nHeaderWidth;
	LTVector vCol = g_pLayoutMgr->GetVector(pTag,"TextColor");
	uint8 nR = (uint8)vCol.x;
	uint8 nG = (uint8)vCol.y;
	uint8 nB = (uint8)vCol.z;
	uint32 color = SET_ARGB(0xFF,nR,nG,nB);

	char szFrame[128] = "";
	g_pLayoutMgr->GetString(pTag,"Frame",szFrame,sizeof(szFrame));

	m_Dlg.Create(g_pInterfaceResMgr->GetTexture(szFrame),m_nWidth,m_nWidth);
	m_Dlg.Show(LTTRUE);
	m_Dlg.SetScale(1.0f);

	for (int i = 0; i < MAX_DECISION_CHOICES; i++)
	{
		if (m_pText[i])
		{
			m_Dlg.SetControlOffset(m_pText[i],offset);
			m_pText[i]->SetFont(m_pFont,m_nFontSize);
		}
		else
		{
			char szTmp[4];
			sprintf(szTmp,"%d.",i+1);
			m_pText[i] = debug_new(CLTGUIColumnCtrl);
			m_pText[i]->Create(LTNULL,LTNULL,m_pFont,m_nFontSize,LTNULL);
			m_pText[i]->AddColumn(szTmp,nHeaderWidth);
			m_pText[i]->AddColumn("X",nTextWidth);

			m_Dlg.AddControl(m_pText[i],offset);
		}

		m_pText[i]->SetColors(color,color,color);
//		m_pText[i]->SetFixedWidth(nTextWidth);

		offset.y += m_pText[i]->GetBaseHeight() + 4;

	}

	m_Dlg.SetBasePos(m_BasePos);

	m_Dlg.SetSize(m_nWidth,(offset.y+m_Offset.y));

	m_Dlg.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());

#ifdef _TRONBUILD
	UpdateArchiveBinLayout();
#endif
}



void CHUDDecision::OnObjectRemove(HLOCALOBJ hObj)
{
	if (!hObj || m_hObject != hObj) return;

	m_hObject = LTNULL;
	m_bVisible = LTFALSE;

}

#ifdef _TRONBUILD

// Retail strings of CRES: "%1!d! Energy".
#define IDS_ARCHIVEBIN_ENERGY		3248

void CHUDDecision::UpdateArchiveBinLayout()
{
	const char *pTag = "DecisionWindow2";
	if (!g_pLayoutMgr->Exist(pTag))
	{
		g_pLTClient->CPrint("CHUDDecision: the layout has no [%s]. The archive bin window uses [DecisionWindow].", pTag);
		pTag = "DecisionWindow";
	}

	LTIntPt basePos = g_pLayoutMgr->GetPoint(pTag,"Pos");
	CUIFont* pFont = g_pInterfaceResMgr->GetFont((uint8)g_pLayoutMgr->GetInt(pTag,"Font"));
	uint8 nFontSize = (uint8)g_pLayoutMgr->GetInt(pTag,"FontSize");
	m_nBinWidth = (uint16)g_pLayoutMgr->GetInt(pTag,"Width");
	m_BinOffset = g_pLayoutMgr->GetPoint(pTag,"TextOffset");

	LTVector vCol = g_pLayoutMgr->GetVector(pTag,"TextColor");
	uint32 color = SET_ARGB(0xFF,(uint8)vCol.x,(uint8)vCol.y,(uint8)vCol.z);

	char szFrame[128] = "";
	g_pLayoutMgr->GetString(pTag,"Frame",szFrame,sizeof(szFrame));
	m_BinDlg.Create(g_pInterfaceResMgr->GetTexture(szFrame),m_nBinWidth,m_nBinWidth);
	m_BinDlg.Show(LTTRUE);
	m_BinDlg.SetScale(1.0f);

	// Columns: number, name, build, condition, cost.
	uint16 nTextWidth = m_nBinWidth - 2 * m_BinOffset.x;
	uint16 nNumberWidth = 2 * nFontSize;
	uint16 nBuildWidth = nTextWidth / 7;
	uint16 nConditionWidth = nTextWidth / 6;
	uint16 nCostWidth = nTextWidth / 5;
	uint16 nNameWidth = nTextWidth - nNumberWidth - nBuildWidth - nConditionWidth - nCostWidth;

	LTIntPt offset = m_BinOffset;
	for (int i = 0; i < MAX_DECISION_CHOICES; i++)
	{
		if (!m_pBinRow[i])
		{
			char szNumber[4];
			sprintf(szNumber, "%d.", i + 1);
			m_pBinRow[i] = debug_new(CLTGUIColumnCtrl);
			m_pBinRow[i]->Create(LTNULL,LTNULL,pFont,nFontSize,LTNULL);
			m_pBinRow[i]->AddColumn(szNumber,nNumberWidth);
			m_pBinRow[i]->AddColumn(" ",nNameWidth,LTTRUE);
			m_pBinRow[i]->AddColumn(" ",nBuildWidth,LTTRUE);
			m_pBinRow[i]->AddColumn(" ",nConditionWidth,LTTRUE);
			m_pBinRow[i]->AddColumn(" ",nCostWidth,LTTRUE);
			m_BinDlg.AddControl(m_pBinRow[i],offset);
		}
		else
		{
			m_BinDlg.SetControlOffset(m_pBinRow[i],offset);
			m_pBinRow[i]->SetFont(pFont,nFontSize);
		}
		m_pBinRow[i]->SetColors(color,color,color);
		offset.y += m_pBinRow[i]->GetBaseHeight() + 4;
	}

	m_BinDlg.SetBasePos(basePos);
	m_BinDlg.SetSize(m_nBinWidth,(offset.y+m_BinOffset.y));
	m_BinDlg.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());
}

// Reads the rows of an archive bin window: for each item, its type, name, build, condition and cost.
void CHUDDecision::FillArchiveBinWindow(ILTMessage_Read *pMsg)
{
	uint8 nRows = pMsg->Readuint8();

	m_BinDlg.SetScale(1.0f);
	LTIntPt offset = m_BinOffset;
	for (int i = 0; i < nRows || i < MAX_DECISION_CHOICES; i++)
	{
		if (i >= nRows)
		{
			if (i < MAX_DECISION_CHOICES && m_pBinRow[i])
				m_pBinRow[i]->Show(LTFALSE);
			continue;
		}

		char szType[64], szName[128], szBuild[64], szCondition[64];
		pMsg->ReadString(szType, sizeof(szType));
		pMsg->ReadString(szName, sizeof(szName));
		pMsg->ReadString(szBuild, sizeof(szBuild));
		pMsg->ReadString(szCondition, sizeof(szCondition));
		uint32 nCost = pMsg->Readuint32();

		if (i >= MAX_DECISION_CHOICES || !m_pBinRow[i])
			continue;

		char szText[256];
		FormatArchiveBinItemName(szType, szName, szText, sizeof(szText));
		m_pBinRow[i]->GetColumn(1)->SetString(szText);
		m_pBinRow[i]->GetColumn(2)->SetString(szBuild[0] ? szBuild : " ");
		m_pBinRow[i]->GetColumn(3)->SetString(szCondition[0] ? szCondition : " ");
		// Retail shows the cost only when it is not 0, so core dump rows have no cost.
		if (nCost > 0)
			FormatString(IDS_ARCHIVEBIN_ENERGY, szText, sizeof(szText), nCost);
		else
			strcpy(szText, " ");
		m_pBinRow[i]->GetColumn(4)->SetString(szText);

		m_pBinRow[i]->Show(LTTRUE);
		m_BinDlg.SetControlOffset(m_pBinRow[i],offset);
		offset.y += m_pBinRow[i]->GetHeight() + 4;
	}

	m_BinDlg.SetSize(m_nBinWidth,(offset.y+m_BinOffset.y));
	m_BinDlg.ApplyPosition(m_fScale, g_pInterfaceResMgr->Get4x3Offset());
}

#endif
