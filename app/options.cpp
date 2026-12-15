#include "app/options.hpp"

#include "core/i18n.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string>

#ifndef GTOP_VERSION
#define GTOP_VERSION "dev"
#endif

namespace gtop::app {
namespace {

bool parseInt(const std::string &value, int &result) {
	if (value.empty()) return false;
	char *end = nullptr;
	const long parsed = std::strtol(value.c_str(), &end, 10);
	if (end == value.c_str() || *end != '\0') return false;
	if (parsed < 0 || parsed > 60 * 60 * 1000) return false;
	result = static_cast<int>(parsed);
	return true;
}

bool parseInterval(const std::string &value, int &milliseconds) {
	std::string number = value;
	int multiplier = 1;
	std::string lowered = value;
	std::transform(lowered.begin(), lowered.end(), lowered.begin(),
	               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (lowered.size() > 2 && lowered.substr(lowered.size() - 2) == "ms") {
		number = value.substr(0, value.size() - 2);
	} else if (!lowered.empty() && lowered.back() == 's') {
		number = value.substr(0, value.size() - 1);
		multiplier = 1000;
	}
	int parsed = 0;
	if (!parseInt(number, parsed)) return false;
	const long long total = static_cast<long long>(parsed) * multiplier;
	if (total < 100 || total > 60000) return false;
	milliseconds = static_cast<int>(total);
	return true;
}

} // namespace

ParseResult parseOptions(int argc, char *argv[]) {
	ParseResult result;
	Options &options = result.options;
	for (int i = 1; i < argc; ++i) {
		const std::string argument(argv[i]);
		if (argument == "--once") {
			options.once = true;
		} else if (argument == "--no-clear") {
			options.noClear = true;
		} else if (argument == "--no-alt-screen") {
			options.noAltScreen = true;
		} else if (argument == "--no-color") {
			options.noColor = true;
		} else if (argument == "--color") {
			options.forceColor = true;
		} else if (argument == "--ascii") {
			options.ascii = true;
		} else if (argument == "--help" || argument == "-h") {
			options.help = true;
		} else if (argument == "--version" || argument == "-v") {
			options.version = true;
		} else if (argument == "--interval") {
			if (i + 1 >= argc) {
				result.error = i18n::tr(i18n::Text::ErrorIntervalValue);
				return result;
			}
			const std::string value(argv[++i]);
			if (!parseInterval(value, options.intervalMs)) {
				result.error = i18n::tr(i18n::Text::ErrorInvalidInterval, {value});
				return result;
			}
		} else if (argument.rfind("--interval=", 0) == 0) {
			const std::string value = argument.substr(11);
			if (!parseInterval(value, options.intervalMs)) {
				result.error = i18n::tr(i18n::Text::ErrorInvalidInterval, {value});
				return result;
			}
		} else if (argument == "--frames") {
			if (i + 1 >= argc || !parseInt(argv[i + 1], options.frames) ||
			    options.frames < 1) {
				result.error = i18n::tr(i18n::Text::ErrorFramesValue);
				return result;
			}
			++i;
		} else if (argument.rfind("--frames=", 0) == 0) {
			const std::string value = argument.substr(9);
			if (!parseInt(value, options.frames) || options.frames < 1) {
				result.error = i18n::tr(i18n::Text::ErrorInvalidFrames, {value});
				return result;
			}
		} else if (argument == "--lang" || argument.rfind("--lang=", 0) == 0) {
			std::string value;
			if (argument == "--lang") {
				if (i + 1 >= argc) {
					result.error = i18n::tr(i18n::Text::ErrorLangValue);
					return result;
				}
				value = argv[++i];
			} else {
				value = argument.substr(7);
			}
			if (value == "auto") {
				i18n::setLanguage(i18n::fromEnvironment());
				options.language = value;
			} else {
				bool ok = false;
				const auto parsed = i18n::parseLanguage(value, ok);
				if (!ok) {
					result.error = i18n::tr(i18n::Text::ErrorInvalidLang, {value});
					return result;
				}
				i18n::setLanguage(parsed);
				options.language = value;
			}
		} else {
			result.error = i18n::tr(i18n::Text::ErrorUnknownOption, {argument});
			return result;
		}
	}
	return result;
}

std::string usage() {
	std::ostringstream out;
	out << i18n::tr(i18n::Text::Usage) << "\n\n"
	    << i18n::tr(i18n::Text::UsageDescription) << "\n\n"
	    << i18n::tr(i18n::Text::OptionsHeader) << "\n"
	    << i18n::tr(i18n::Text::OptionOnce) << "\n"
	    << i18n::tr(i18n::Text::OptionFrames) << "\n"
	    << i18n::tr(i18n::Text::OptionInterval) << "\n"
	    << i18n::tr(i18n::Text::OptionNoClear) << "\n"
	    << i18n::tr(i18n::Text::OptionNoAltScreen) << "\n"
	    << i18n::tr(i18n::Text::OptionNoColor) << "\n"
	    << i18n::tr(i18n::Text::OptionColor) << "\n"
	    << i18n::tr(i18n::Text::OptionAscii) << "\n"
	    << i18n::tr(i18n::Text::OptionLang) << "\n"
	    << i18n::tr(i18n::Text::OptionHelp) << "\n"
	    << i18n::tr(i18n::Text::OptionVersion) << "\n\n"
	    << i18n::tr(i18n::Text::KeysHint) << "\n";
	return out.str();
}

std::string versionText() {
	return std::string("Gtop ") + GTOP_VERSION;
}

} // namespace gtop::app
