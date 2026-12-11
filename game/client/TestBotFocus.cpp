#include "Stdafx.h"
#include "TestBot.h"
#include <ctype.h>

// fight only <name>: the fight takes only this AI as a target and chases only it. The other enemies stay threats: the
// fight still dodges them, takes cover from them and counts them. m05-01: the Seeker stays down while the resource hogs
// live (hogcounter), so the fight must not kill the hogs before the Seeker.
namespace
{
	std::string FocusLower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}
}

void CTestBot::ParseFocusOption(const std::vector<std::string>& a)
{
	m_Fight.sOnly.clear();
	for (size_t i = 0; i + 1 < a.size(); ++i)
	{
		if (FocusLower(a[i]) == "only") m_Fight.sOnly = FocusLower(a[i + 1]);
	}
}

bool CTestBot::FocusAllows(const ThreatInfo* pThreat) const
{
	if (m_Fight.sOnly.empty()) return true;
	return pThreat && FocusLower(pThreat->sName) == m_Fight.sOnly;
}
