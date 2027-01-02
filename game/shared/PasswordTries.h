// ----------------------------------------------------------------------- //
//
// MODULE  : PasswordTries.h
//
// PURPOSE : Limits the wrong passwords that one address can send to the host.
//           Rules only, without the engine: tests/ClientMsgRules tests them.
//
// ----------------------------------------------------------------------- //

#ifndef __PASSWORD_TRIES_H__
#define __PASSWORD_TRIES_H__

#include <cstddef>
#include <cstdint>
#include <vector>

class CPasswordTries
{
	public :

		static const int	kMaxWrong = 5;
		static constexpr double	kWaitTime = 60.0;
		static const size_t	kMaxAddresses = 256;

		// Times are in seconds, from a clock that never goes back.
		bool	IsBlocked(uint32_t nAddress, double fNow)
		{
			Forget(fNow);
			const Entry* pEntry = Find(nAddress);
			return pEntry && pEntry->nWrong >= kMaxWrong;
		}

		void	OnWrong(uint32_t nAddress, double fNow)
		{
			Forget(fNow);
			Entry* pEntry = Find(nAddress);
			if (!pEntry)
			{
				// The oldest entry is the first one.
				if (m_Entries.size() >= kMaxAddresses)
					m_Entries.erase(m_Entries.begin());
				m_Entries.push_back({ nAddress, 0, fNow });
				pEntry = &m_Entries.back();
			}
			pEntry->nWrong++;
			pEntry->fLast = fNow;
		}

		void	OnRight(uint32_t nAddress)
		{
			for (size_t i = 0; i < m_Entries.size(); i++)
			{
				if (m_Entries[i].nAddress != nAddress) continue;
				m_Entries.erase(m_Entries.begin() + i);
				return;
			}
		}

	private :

		struct Entry
		{
			uint32_t	nAddress;
			int			nWrong;
			double		fLast;
		};

		Entry*	Find(uint32_t nAddress)
		{
			for (Entry& entry : m_Entries)
			{
				if (entry.nAddress == nAddress) return &entry;
			}
			return nullptr;
		}

		void	Forget(double fNow)
		{
			for (size_t i = 0; i < m_Entries.size(); )
			{
				if (fNow - m_Entries[i].fLast >= kWaitTime) m_Entries.erase(m_Entries.begin() + i);
				else i++;
			}
		}

		std::vector<Entry>	m_Entries;
};

#endif // __PASSWORD_TRIES_H__
