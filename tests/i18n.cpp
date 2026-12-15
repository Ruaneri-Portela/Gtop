#include "core/i18n.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void require(bool condition, const char *message) {
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
		std::exit(1);
	}
}

} // namespace

int main() {
	using gtop::i18n::Language;
	using gtop::i18n::Text;

	bool ok = false;
	require(gtop::i18n::parseLanguage("pt-BR", ok) == Language::PtBR && ok,
	        "pt-BR should parse");
	require(gtop::i18n::parseLanguage("en_US", ok) == Language::EnUS && ok,
	        "en_US should parse");
	gtop::i18n::parseLanguage("xx", ok);
	require(!ok, "unknown language should fail");

	for (int index = 0; index < static_cast<int>(Text::Count); ++index) {
		const auto id = static_cast<Text>(index);
		gtop::i18n::setLanguage(Language::EnUS);
		require(gtop::i18n::tr(id)[0] != '\0', "every text needs an English entry");
		gtop::i18n::setLanguage(Language::PtBR);
		require(gtop::i18n::tr(id)[0] != '\0', "every text needs a Portuguese entry");
	}

	gtop::i18n::setLanguage(Language::PtBR);
	const std::string formatted =
		gtop::i18n::tr(Text::MoreProcesses, {std::string("3")});
	require(formatted.find("3") != std::string::npos,
	        "placeholder should be replaced");

	std::cout << "PASS: i18n catalog and language parsing\n";
	return 0;
}
