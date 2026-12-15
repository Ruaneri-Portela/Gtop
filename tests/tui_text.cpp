#include "tui/text.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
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
	require(gtop::text::displayWidth("abc") == 3, "ASCII width");
	require(gtop::text::displayWidth("ação") == 4, "Latin accents are one column");
	require(gtop::text::displayWidth("\xE6\x97\xA5\xE6\x9C\xAC") == 4,
	        "CJK characters are two columns");
	require(gtop::text::displayWidth("") == 0, "empty width");

	require(gtop::text::truncate("abcdef", 4, true) == "abc\xE2\x80\xA6",
	        "unicode truncation keeps the ellipsis");
	require(gtop::text::truncate("abcdef", 5, false) == "ab...",
	        "ASCII truncation");
	require(gtop::text::truncate("abc", 5, true) == "abc", "no truncation needed");

	require(gtop::text::padRight("ab", 4) == "ab  ", "right padding");
	require(gtop::text::padLeft("ab", 4) == "  ab", "left padding");

	const std::string gauge = gtop::text::gauge(50, 10, true);
	require(gtop::text::displayWidth(gauge) == 10, "gauge width");
	const std::string asciiGauge = gtop::text::gauge(50, 10, false);
	require(asciiGauge == "=====-----", "ASCII gauge");

	const double nan = std::numeric_limits<double>::quiet_NaN();
	require(gtop::text::gauge(nan, 10, false) == "----------", "invalid gauge");
	require(gtop::text::sparkline({nan, -1, 100}, 3, false) == "??#", "missing history");
	require(gtop::text::truncate("a\x1b[2J\nb", 20, true) == "a?[2J?b",
	        "terminal controls sanitized");

	const auto wrapped = gtop::text::wrap("one two three four", 10);
	require(wrapped.size() == 2 && wrapped[0] == "one two" &&
	            wrapped[1] == "three four",
	        "word wrapping");

	std::cout << "PASS: text layout helpers\n";
	return 0;
}
