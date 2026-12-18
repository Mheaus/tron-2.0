#ifndef __RUN_RECORDER_H__
#define __RUN_RECORDER_H__

#include <string>

// The run recorder (LT_RECORD=<file>): one NDJSON line for each event of a test run, for the replay tools of
// tools/replay. It only observes. The client and the server module each keep a buffer of whole lines and append it to
// the same file with one write on an O_APPEND file, so the lines of the two modules do not mix. docs/test-bot.md has
// the format.
namespace RunRecorder
{
	// Off by default. If LT_RECORD is not set, each hook costs one test of a static bool.
	bool		On();
	// Milliseconds of a steady clock since the epoch of the run. All modules of the process share the epoch.
	unsigned	Ms();
	// Appends one line. The text is a JSON object without the end of line.
	void		Line(const std::string& sJson);
	// Writes the buffer to the file. Line() calls it each 250 ms of real time and when the buffer is full.
	void		Flush();
	// A JSON string with quotes.
	std::string	Quote(const char* sz);
	inline std::string Quote(const std::string& s) { return Quote(s.c_str()); }
	std::string	Format(const char* szFormat, ...)
#if defined(__GNUC__) || defined(__clang__)
		__attribute__((format(printf, 1, 2)))
#endif
		;
}

#endif
