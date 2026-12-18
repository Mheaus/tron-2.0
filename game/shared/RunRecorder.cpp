#include "StdAfx.h"
#include "RunRecorder.h"
#include "TronVersionMgr.h"
#include <chrono>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace
{
	const size_t	kFlushBytes = 64 * 1024;
	const unsigned	kFlushMs = 250;
	const char*		kEpochVar = "LT_RECORD_EPOCH";

	long long SteadyMs()
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	struct Writer
	{
		bool		bOn;
		int			nFile;
		long long	nEpoch;
		unsigned	nLastFlush;
		std::string	sBuffer;

		Writer() : bOn(false), nFile(-1), nEpoch(0), nLastFlush(0)
		{
			const char* szFile = getenv("LT_RECORD");
			if (!szFile || !szFile[0]) return;
			nFile = open(szFile, O_WRONLY | O_CREAT | O_APPEND, 0644);
			if (nFile < 0)
			{
				fprintf(stderr, "LT_RECORD: cannot open %s: the recorder stays off\n", szFile);
				return;
			}
			bOn = true;
			sBuffer.reserve(kFlushBytes * 2);
			// The first module of the process sets the epoch and writes the header. A module that the engine loads
			// again reads the epoch from the environment.
			const char* szEpoch = getenv(kEpochVar);
			if (szEpoch && szEpoch[0])
			{
				nEpoch = atoll(szEpoch);
			}
			else
			{
				nEpoch = SteadyMs();
				char szValue[32];
				snprintf(szValue, sizeof(szValue), "%lld", nEpoch);
				setenv(kEpochVar, szValue, 1);
				long long nWall = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
				const char* szHz = getenv("LT_RECORD_HZ");
				Append(RunRecorder::Format("{\"k\":\"hdr\",\"t\":0,\"v\":1,\"wall\":%lld,\"pid\":%d,\"build\":%s,\"hz\":%d}", nWall, (int)getpid(),
					RunRecorder::Quote(CTronVersionMgr::GetBuildCommit()).c_str(), szHz && atoi(szHz) > 0 ? atoi(szHz) : 10));
			}
		}

		~Writer()
		{
			Write();
			if (nFile >= 0) close(nFile);
		}

		void Append(const std::string& s)
		{
			sBuffer += s;
			sBuffer += '\n';
		}

		void Write()
		{
			nLastFlush = Now();
			if (nFile < 0 || sBuffer.empty()) return;
			size_t nDone = 0;
			while (nDone < sBuffer.size())
			{
				ssize_t n = write(nFile, sBuffer.data() + nDone, sBuffer.size() - nDone);
				if (n <= 0) break;
				nDone += (size_t)n;
			}
			sBuffer.clear();
		}

		unsigned Now() const { return (unsigned)(SteadyMs() - nEpoch); }
	};

	Writer& TheWriter()
	{
		static Writer s_Writer;
		return s_Writer;
	}
}

bool RunRecorder::On()
{
	static const bool s_bOn = TheWriter().bOn;
	return s_bOn;
}

unsigned RunRecorder::Ms()
{
	return TheWriter().Now();
}

void RunRecorder::Line(const std::string& sJson)
{
	Writer& w = TheWriter();
	if (!w.bOn) return;
	w.Append(sJson);
	if (w.sBuffer.size() >= kFlushBytes || w.Now() - w.nLastFlush >= kFlushMs) w.Write();
}

void RunRecorder::Flush()
{
	TheWriter().Write();
}

std::string RunRecorder::Quote(const char* sz)
{
	std::string s = "\"";
	for (const unsigned char* p = (const unsigned char*)(sz ? sz : ""); *p; ++p)
	{
		if (*p == '"' || *p == '\\') { s += '\\'; s += (char)*p; }
		else if (*p < 0x20) { char szEsc[8]; snprintf(szEsc, sizeof(szEsc), "\\u%04x", *p); s += szEsc; }
		// The game text is Latin-1: a byte over 127 is not valid UTF-8 alone.
		else if (*p >= 0x80) { s += (char)(0xC0 | (*p >> 6)); s += (char)(0x80 | (*p & 0x3F)); }
		else s += (char)*p;
	}
	return s + "\"";
}

std::string RunRecorder::Format(const char* szFormat, ...)
{
	char szBuf[2048];
	va_list args;
	va_start(args, szFormat);
	int n = vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
	va_end(args);
	if (n < (int)sizeof(szBuf)) return szBuf;
	std::string s((size_t)n + 1, '\0');
	va_start(args, szFormat);
	vsnprintf(&s[0], s.size(), szFormat, args);
	va_end(args);
	s.resize((size_t)n);
	return s;
}
