#include "Stdafx.h"
#include "RetailStrings.h"

#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
	const char* const kRetailResourceFile = "CRES.DLL";
	const uint32 kResourceTypeString = 6;
	const uint32 kSubdirectoryFlag = 0x80000000;

	class CPEImage
	{
	public:
		explicit CPEImage(const std::vector<uint8>& data) : m_Data(data) {}

		bool Read16(uint32 nOffset, uint16& nValue) const
		{
			if (nOffset + 2 > m_Data.size()) return false;
			nValue = (uint16)(m_Data[nOffset] | (m_Data[nOffset + 1] << 8));
			return true;
		}

		bool Read32(uint32 nOffset, uint32& nValue) const
		{
			if (nOffset + 4 > m_Data.size()) return false;
			nValue = (uint32)m_Data[nOffset] | ((uint32)m_Data[nOffset + 1] << 8) |
				((uint32)m_Data[nOffset + 2] << 16) | ((uint32)m_Data[nOffset + 3] << 24);
			return true;
		}

		bool Init()
		{
			uint32 nPEOffset;
			uint32 nSignature;
			if (!Read32(0x3C, nPEOffset) || !Read32(nPEOffset, nSignature) || nSignature != 0x00004550)
				return false;

			uint32 nCoff = nPEOffset + 4;
			uint16 nSections, nOptionalSize, nMagic;
			if (!Read16(nCoff + 2, nSections) || !Read16(nCoff + 16, nOptionalSize))
				return false;

			uint32 nOptional = nCoff + 20;
			if (!Read16(nOptional, nMagic) || nMagic != 0x10B)
				return false;

			// Data directory 2 of a PE32 optional header is the resource table.
			if (!Read32(nOptional + 112, m_nResourceRVA))
				return false;

			uint32 nSectionTable = nOptional + nOptionalSize;
			for (uint16 i = 0; i < nSections; ++i)
			{
				uint32 nSection = nSectionTable + i * 40;
				Section s;
				if (!Read32(nSection + 8, s.nVirtualSize) || !Read32(nSection + 12, s.nVirtualAddress) ||
					!Read32(nSection + 16, s.nRawSize) || !Read32(nSection + 20, s.nRawOffset))
					return false;
				m_Sections.push_back(s);
			}

			return RVAToOffset(m_nResourceRVA, m_nResourceOffset);
		}

		bool RVAToOffset(uint32 nRVA, uint32& nOffset) const
		{
			for (const Section& s : m_Sections)
			{
				uint32 nSize = s.nVirtualSize ? s.nVirtualSize : s.nRawSize;
				if (nRVA >= s.nVirtualAddress && nRVA < s.nVirtualAddress + nSize)
				{
					nOffset = nRVA - s.nVirtualAddress + s.nRawOffset;
					return true;
				}
			}
			return false;
		}

		// Calls fn(nId, nEntryValue) for each entry of the resource directory at nDirOffset.
		template <typename Fn>
		bool ForEachEntry(uint32 nDirOffset, Fn fn) const
		{
			uint16 nNamed, nIds;
			uint32 nDir = m_nResourceOffset + nDirOffset;
			if (!Read16(nDir + 12, nNamed) || !Read16(nDir + 14, nIds))
				return false;

			for (uint32 i = 0; i < (uint32)nNamed + nIds; ++i)
			{
				uint32 nName, nValue;
				if (!Read32(nDir + 16 + i * 8, nName) || !Read32(nDir + 20 + i * 8, nValue))
					return false;
				fn(nName, nValue);
			}
			return true;
		}

		uint32 ResourceOffset() const { return m_nResourceOffset; }
		const std::vector<uint8>& Data() const { return m_Data; }

	private:
		struct Section
		{
			uint32 nVirtualSize;
			uint32 nVirtualAddress;
			uint32 nRawSize;
			uint32 nRawOffset;
		};

		const std::vector<uint8>& m_Data;
		std::vector<Section> m_Sections;
		uint32 m_nResourceRVA = 0;
		uint32 m_nResourceOffset = 0;
	};

	// Windows LoadStringA converts to code page 1252. Characters outside it become '?'.
	char ToCodePage1252(uint16 c)
	{
		if (c < 0x80 || (c >= 0xA0 && c <= 0xFF)) return (char)c;
		switch (c)
		{
			case 0x2018: return (char)0x91;
			case 0x2019: return (char)0x92;
			case 0x201C: return (char)0x93;
			case 0x201D: return (char)0x94;
			case 0x2022: return (char)0x95;
			case 0x2013: return (char)0x96;
			case 0x2014: return (char)0x97;
			case 0x2026: return (char)0x85;
			case 0x2122: return (char)0x99;
			default: return '?';
		}
	}

	void ReadStringBlock(const CPEImage& image, uint32 nBlockId, uint32 nDataEntry,
		std::unordered_map<int, std::string>& table)
	{
		uint32 nDataRVA, nDataSize, nDataOffset;
		uint32 nEntry = image.ResourceOffset() + nDataEntry;
		if (!image.Read32(nEntry, nDataRVA) || !image.Read32(nEntry + 4, nDataSize) ||
			!image.RVAToOffset(nDataRVA, nDataOffset))
			return;

		// A block holds 16 strings: block n holds the IDs (n - 1) * 16 to (n - 1) * 16 + 15.
		uint32 nPos = nDataOffset;
		uint32 nEnd = nDataOffset + nDataSize;
		for (uint32 i = 0; i < 16 && nPos + 2 <= nEnd; ++i)
		{
			uint16 nLen;
			if (!image.Read16(nPos, nLen)) return;
			nPos += 2;
			if (nPos + nLen * 2 > nEnd) return;

			if (nLen)
			{
				std::string s;
				s.reserve(nLen);
				for (uint16 c = 0; c < nLen; ++c)
				{
					uint16 ch;
					image.Read16(nPos + c * 2, ch);
					s.push_back(ToCodePage1252(ch));
				}
				table.emplace((int)((nBlockId - 1) * 16 + i), std::move(s));
			}
			nPos += nLen * 2;
		}
	}

	bool ParseStringTable(const std::vector<uint8>& data, std::unordered_map<int, std::string>& table)
	{
		CPEImage image(data);
		if (!image.Init()) return false;

		return image.ForEachEntry(0, [&](uint32 nType, uint32 nTypeValue)
		{
			if (nType != kResourceTypeString || !(nTypeValue & kSubdirectoryFlag)) return;

			image.ForEachEntry(nTypeValue & ~kSubdirectoryFlag, [&](uint32 nBlockId, uint32 nBlockValue)
			{
				if (!(nBlockValue & kSubdirectoryFlag)) return;

				bool bDone = false;
				image.ForEachEntry(nBlockValue & ~kSubdirectoryFlag, [&](uint32, uint32 nLangValue)
				{
					// The retail DLL has one language. Use the first one.
					if (bDone || (nLangValue & kSubdirectoryFlag)) return;
					ReadStringBlock(image, nBlockId, nLangValue, table);
					bDone = true;
				});
			});
		});
	}

	const std::unordered_map<int, std::string>& GetRetailTable()
	{
		static std::unordered_map<int, std::string> s_Table;
		static bool s_bLoaded = false;
		if (s_bLoaded) return s_Table;
		s_bLoaded = true;

		ILTStream* pStream = LTNULL;
		if (g_pLTClient->OpenFile(kRetailResourceFile, &pStream) != LT_OK || !pStream)
		{
			g_pLTClient->CPrint("Cannot open %s. Mount GameDLL.rez to get the retail dialogue text.", kRetailResourceFile);
			return s_Table;
		}

		std::vector<uint8> data(pStream->GetLen());
		pStream->Read(data.data(), (uint32)data.size());
		pStream->Release();

		if (!ParseStringTable(data, s_Table))
		{
			g_pLTClient->CPrint("Cannot read the string table of %s.", kRetailResourceFile);
		}
		g_pLTClient->CPrint("Read %u strings from %s for the IDs that libCRes lacks.", (uint32)s_Table.size(), kRetailResourceFile);
		return s_Table;
	}
}

uint32 LoadRetailString(int nId, char* pBuf, uint32 nBufLen)
{
	if (!pBuf || !nBufLen) return 0;

	const std::unordered_map<int, std::string>& table = GetRetailTable();
	auto it = table.find(nId);
	if (it == table.end()) return 0;

	uint32 nLen = (uint32)it->second.size();
	if (nLen >= nBufLen) nLen = nBufLen - 1;
	memcpy(pBuf, it->second.data(), nLen);
	pBuf[nLen] = '\0';
	return nLen;
}

uint32 FormatRetailString(int nId, char* pBuf, uint32 nBufLen, int nArg1, int nArg2)
{
	if (!pBuf || !nBufLen) return 0;
	char szFormat[256];
	if (!LoadRetailString(nId, szFormat, sizeof(szFormat)))
	{
		pBuf[0] = 0;
		return 0;
	}

	std::string sOut;
	for (const char* p = szFormat; *p; ++p)
	{
		// An insert is %<n>!<printf format>!. These strings use d only.
		if (p[0] == '%' && (p[1] == '1' || p[1] == '2') && p[2] == '!')
		{
			const char* pEnd = strchr(p + 3, '!');
			if (pEnd)
			{
				sOut += std::to_string(p[1] == '1' ? nArg1 : nArg2);
				p = pEnd;
				continue;
			}
		}
		sOut += *p;
	}
	strncpy(pBuf, sOut.c_str(), nBufLen - 1);
	pBuf[nBufLen - 1] = 0;
	return (uint32)strlen(pBuf);
}
