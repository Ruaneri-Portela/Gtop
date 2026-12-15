#include "app/app.hpp"
#include "app/options.hpp"
#include "core/i18n.hpp"

#include <iostream>

int main(int argc, char *argv[]) {
	gtop::i18n::setLanguage(gtop::i18n::fromEnvironment());
	const auto parsed = gtop::app::parseOptions(argc, argv);
	if (!parsed.error.empty()) {
		std::cerr << parsed.error << "\n"
		          << gtop::i18n::tr(gtop::i18n::Text::UseHelp) << "\n";
		return 2;
	}
	if (parsed.options.help) {
		std::cout << gtop::app::usage();
		return 0;
	}
	if (parsed.options.version) {
		std::cout << gtop::app::versionText() << "\n";
		return 0;
	}
	return gtop::app::run(parsed.options);
}
