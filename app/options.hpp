#pragma once

#include <string>

namespace gtop::app {

struct Options {
	bool once = false;
	bool noClear = false;
	bool noAltScreen = false;
	bool noColor = false;
	bool forceColor = false;
	bool ascii = false;
	bool help = false;
	bool version = false;
	int intervalMs = 1000;
	int frames = -1;
	std::string language;
};

struct ParseResult {
	Options options;
	std::string error;
};

ParseResult parseOptions(int argc, char *argv[]);

std::string usage();
std::string versionText();

} // namespace gtop::app
