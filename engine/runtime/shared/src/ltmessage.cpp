
#include "bdefs.h"

#include "ltmessage.h"
#include "stringmgr.h"
#include "de_objects.h"

// Compressor interface
#include "compress.h"

#include <vector>
static ICompress* g_pCompressor;
define_holder(ICompress, g_pCompressor);

//////////////////////////////////////////////////////////////////////////////
// CLTMessage_Write implementation

void CLTMessage_Write::WriteMessage(const ILTMessage_Read *pMsg)
{
	const CLTMessage_Read *pRead = reinterpret_cast<const CLTMessage_Read *>(pMsg);
	m_cPacket.Writeuint16(pRead->Size());
	m_cPacket.WritePacket(pRead->GetPacket());
}

void CLTMessage_Write::WriteMessageRaw(const ILTMessage_Read *pMsg)
{
	const CLTMessage_Read *pRead = reinterpret_cast<const CLTMessage_Read *>(pMsg);
	m_cPacket.WritePacket(pRead->GetPacket());
}

void CLTMessage_Write::WriteHString(HSTRING hString)
{
	uint8 *pBytes;
	int numBytes;

	if(hString)
	{
		pBytes = str_GetStringBytes(hString, &numBytes);
		m_cPacket.Writeuint16((uint16)numBytes);
		m_cPacket.WriteData(pBytes, numBytes * 8);
	}
	else
	{
		m_cPacket.Writeuint16(0xFFFF);
	}
}

void CLTMessage_Write::WriteCompLTVector(CPacket_Write &cPacket, const LTVector &vVec)
{
	CompVector compVec;
	g_pCompressor->EncodeCompressVector(&compVec, &vVec);

	cPacket.Writefloat(compVec.fA);
	cPacket.Writeuint16((uint16)compVec.dwB);
	cPacket.Writeuint16((uint16)compVec.dwC);
	cPacket.Writeuint8(compVec.order);
}

void CLTMessage_Write::WriteCompLTRotation(CPacket_Write &cPacket, const LTRotation &cRotation)
{
	CompRot compRot;
	g_pCompressor->EncodeCompressRotation(&cRotation, &compRot);

	cPacket.Writeint8(compRot.m_Bytes[0]);
	cPacket.Writeint8(compRot.m_Bytes[1]);
	cPacket.Writeint8(compRot.m_Bytes[2]);
	if (compRot.m_Bytes[0] >= 0)
	{
		cPacket.Writeint8(compRot.m_Bytes[3]);
		cPacket.Writeint8(compRot.m_Bytes[4]);
		cPacket.Writeint8(compRot.m_Bytes[5]);
	}
}

void CLTMessage_Write::WriteHStringFormatted(int nStringCode, ...)
{
	va_list marker;

	va_start(marker, nStringCode);
	WriteHStringArgList(nStringCode, &marker);
	va_end(marker);
}

void CLTMessage_Write::WriteHStringArgList(int nStringCode, va_list *pList)
{
	uint8 *pBuffer;
	uint32 nLength;

	pBuffer = FormatHString(nStringCode, pList, &nLength);

	if (pBuffer)
	{	
		m_cPacket.Writeuint16((uint16)nLength);
		m_cPacket.WriteData(pBuffer, nLength * 8);
		str_FreeStringBuffer(pBuffer);
	}
	else
	{
		m_cPacket.Writeuint16(0);
	}
}

void CLTMessage_Write::WriteStringAsHString(const char *pString)
{
	if (pString)
	{
		uint32 nLength = (uint32)strlen(pString) + 1;
		m_cPacket.Writeuint16((uint16)nLength);
		m_cPacket.WriteData(pString, nLength * 8);
	}
	else
	{
		m_cPacket.Writeuint16(0xFFFF);
	}
}

void CLTMessage_Write::WriteObject(CPacket_Write &cPacket, HOBJECT hObj)
{
	if (hObj)
	{
		cPacket.Writeuint16(hObj->m_ObjectID);
	}
	else
	{
		cPacket.Writeuint16(0xFFFF);
	}
}

void CLTMessage_Write::WriteYRotation(CPacket_Write &cPacket, const LTRotation &cRotation)
{
	LTVector forward = cRotation.Forward();
	float fAngle = (float)atan2(forward.x, forward.z);
	cPacket.Writeint8((int8)(fAngle * (127.0f / MATH_PI)));
}

static void LogNonFinite(const char *pszFormat, const char *pszWhat)
{
	static uint32 s_nCount = 0;
	if (s_nCount < 16)
		dsi_ConsolePrint(pszFormat, pszWhat);
	++s_nCount;
}

void CLTMessage_Write::ReportNonFinite(const char *pszWhat)
{
	LogNonFinite("Message: write of a NaN or infinite %s", pszWhat);
}

//////////////////////////////////////////////////////////////////////////////
// CLTMessage_Read implementation

void CLTMessage_Read::ReportNonFinite(const char *pszWhat) const
{
	LogNonFinite("Message: a NaN or infinite %s from the peer, read as 0", pszWhat);
}

// A peer controls every size in a message. Log the first ones that do not fit.
static void LogBadMessageSize(const char *pszWhat, uint32 nSize, uint32 nLeft)
{
	static uint32 s_nCount = 0;
	if (s_nCount < 16)
		dsi_ConsolePrint("Message: %s of %u bits, %u bits left: the rest of the message is dropped", pszWhat, nSize, nLeft);
	++s_nCount;
}

ILTMessage_Read *CLTMessage_Read::ReadMessage() 
{
	uint32 nSize = m_cPacket.Readuint16();
	if (nSize > m_cPacket.TellEnd())
	{
		LogBadMessageSize("sub-message", nSize, m_cPacket.TellEnd());
		m_cPacket.SeekTo(m_cPacket.Size());
		return Allocate(CPacket_Read());
	}
	ILTMessage_Read *pResult = Allocate(CPacket_Read(m_cPacket, m_cPacket.Tell(), nSize));
	m_cPacket.Seek(nSize);
	return pResult;
}

HSTRING CLTMessage_Read::ReadHString()
{
	uint32 nLength = m_cPacket.Readuint16();

	HSTRING hResult = LTNULL;

	if (nLength == 0xFFFF)
	{
		// Just leave it at LTNULL.
	}
	else if (nLength == 0)
	{
		hResult = str_CreateString((uint8*)"");
	}
	else if (nLength * 8 > m_cPacket.TellEnd())
	{
		LogBadMessageSize("HString", nLength * 8, m_cPacket.TellEnd());
		m_cPacket.SeekTo(m_cPacket.Size());
	}
	else
	{
		// The length comes from the peer, up to 64 KB: keep the buffer off the stack.
		std::vector<uint8> aBuffer(nLength + 1);

		m_cPacket.ReadData(aBuffer.data(), nLength * 8);
		aBuffer[nLength] = 0;

		hResult = str_CreateString(aBuffer.data());
	}

	return hResult;
}

LTVector CLTMessage_Read::ReadCompLTVector(CPacket_Read &cPacket)
{
	CompVector compVec;

	compVec.fA = cPacket.Readfloat();
	if (!std::isfinite(compVec.fA))
	{
		LogNonFinite("Message: a NaN or infinite %s from the peer, read as 0", "compressed LTVector");
		compVec.fA = 0.0f;
	}
	compVec.dwB = cPacket.Readuint16();
	compVec.dwC = cPacket.Readuint16();
	compVec.order = cPacket.Readuint8();

	LTVector vResult;
	g_pCompressor->DecodeCompressVector(&vResult, &compVec);

	return vResult;
}

LTRotation CLTMessage_Read::ReadCompLTRotation(CPacket_Read &cPacket)
{
	CompRot compRot;

	compRot.m_Bytes[0] = cPacket.Readint8();
	compRot.m_Bytes[1] = cPacket.Readint8();
	compRot.m_Bytes[2] = cPacket.Readint8();
	if (compRot.m_Bytes[0] >= 0)
	{
		compRot.m_Bytes[3] = cPacket.Readint8();
		compRot.m_Bytes[4] = cPacket.Readint8();
		compRot.m_Bytes[5] = cPacket.Readint8();
	}

	LTRotation cResult;
	g_pCompressor->UncompressRotation(compRot.m_Bytes, &cResult);

	return cResult;
}

uint32 CLTMessage_Read::ReadHStringAsString(char *pDest, uint32 nMaxLen)
{
	uint32 nLength = m_cPacket.Readuint16();

	if (nLength == 0xFFFF)
		nLength = 0;
	if (!pDest)
		nMaxLen = 0;
	uint32 nCopied = 0;
	if (nMaxLen)
	{
		nCopied = LTMIN(nMaxLen - 1, nLength);
		m_cPacket.ReadData(pDest, nCopied * 8);
		pDest[nCopied] = 0;
	}
	if (nLength > nCopied)
		m_cPacket.Seek((int32)(nLength - nCopied) * 8);

	return nLength;
}

LTRotation CLTMessage_Read::ReadYRotation(CPacket_Read &cPacket)
{
	int8 nAngle = cPacket.Readint8();
	return LTRotation(0.0f, (float)(nAngle) * (MATH_PI / 127.0f), 0.0f);
}

ILTMessage_Read *CLTMessage_Read::PeekMessage() const
{
	uint32 nSize = m_cPacket.Peekuint16();
	uint32 nOffsetTell = m_cPacket.Tell() + 16;
	if (nOffsetTell > m_cPacket.Size() || nSize > (m_cPacket.Size() - nOffsetTell))
	{
		LogBadMessageSize("peeked sub-message", nSize, m_cPacket.TellEnd());
		return Allocate(CPacket_Read());
	}
	ILTMessage_Read *pResult = Allocate(CPacket_Read(m_cPacket, nOffsetTell, nSize));
	return pResult;
}

HSTRING CLTMessage_Read::PeekHString() const 
{
	CPacket_Read cTempPacket(m_cPacket, m_cPacket.Tell());

	uint32 nLength = cTempPacket.Readuint16();

	HSTRING hResult = LTNULL;

	if (nLength == 0xFFFF)
	{
		// Just leave it at LTNULL.
	}
	else if (nLength == 0)
	{
		hResult = str_CreateString((uint8*)"");
	}
	else if (nLength * 8 > cTempPacket.TellEnd())
	{
		LogBadMessageSize("peeked HString", nLength * 8, cTempPacket.TellEnd());
	}
	else
	{
		// The length comes from the peer, up to 64 KB: keep the buffer off the stack.
		std::vector<uint8> aBuffer(nLength + 1);

		cTempPacket.ReadData(aBuffer.data(), nLength * 8);
		aBuffer[nLength] = 0;

		hResult = str_CreateString(aBuffer.data());
	}

	return hResult;
}

LTVector CLTMessage_Read::PeekCompLTVector(const CPacket_Read &cPacket)
{
	CPacket_Read cTempPacket(cPacket, cPacket.Tell());

	CompVector compVec;

	compVec.fA = cTempPacket.Readfloat();
	if (!std::isfinite(compVec.fA))
	{
		LogNonFinite("Message: a NaN or infinite %s from the peer, read as 0", "compressed LTVector");
		compVec.fA = 0.0f;
	}
	compVec.dwB = cTempPacket.Readuint16();
	compVec.dwC = cTempPacket.Readuint16();
	compVec.order = cTempPacket.Readuint8();

	LTVector vResult;
	g_pCompressor->DecodeCompressVector(&vResult, &compVec);

	return vResult;
}

LTRotation CLTMessage_Read::PeekCompLTRotation(const CPacket_Read &cPacket)
{
	CPacket_Read cTempPacket(cPacket, cPacket.Tell());

	CompRot compRot;

	compRot.m_Bytes[0] = cTempPacket.Readint8();
	compRot.m_Bytes[1] = cTempPacket.Readint8();
	compRot.m_Bytes[2] = cTempPacket.Readint8();
	if (compRot.m_Bytes[0] >= 0)
	{
		compRot.m_Bytes[3] = cTempPacket.Readint8();
		compRot.m_Bytes[4] = cTempPacket.Readint8();
		compRot.m_Bytes[5] = cTempPacket.Readint8();
	}

	LTRotation cResult;
	g_pCompressor->UncompressRotation(compRot.m_Bytes, &cResult);

	return cResult;
}

uint32 CLTMessage_Read::PeekHStringAsString(char *pDest, uint32 nMaxLen) const 
{
	CPacket_Read cTempPacket(m_cPacket, m_cPacket.Tell());

	uint32 nLength = cTempPacket.Readuint16();

	if (nLength == 0xFFFF)
		nLength = 0;
	if (!pDest)
		nMaxLen = 0;
	if (nMaxLen)
	{
		uint32 nCopied = LTMIN(nMaxLen - 1, nLength);
		cTempPacket.ReadData(pDest, nCopied * 8);
		pDest[nCopied] = 0;
	}

	return nLength;
}

LTRotation CLTMessage_Read::PeekYRotation(const CPacket_Read &cPacket)
{
	int8 nAngle = cPacket.Peekint8();
	return LTRotation(0.0f, (float)(nAngle) * (MATH_PI / 127.0f), 0.0f);
}
