#include "tui/text.hpp"

#include <algorithm>
#include <cmath>

namespace gtop::text {
namespace {

struct Rune {
	char32_t code = 0;
	int bytes = 1;
	int width = 1;
};

bool continuation(unsigned char byte) { return (byte & 0xC0) == 0x80; }

Rune decode(std::string_view value, size_t index) {
	const auto lead = static_cast<unsigned char>(value[index]);
	Rune rune;
	rune.code = lead;
	if (lead < 0x80) return rune;
	int length = 0;
	char32_t code = 0;
	if ((lead & 0xE0) == 0xC0) {
		length = 2;
		code = lead & 0x1F;
	} else if ((lead & 0xF0) == 0xE0) {
		length = 3;
		code = lead & 0x0F;
	} else if ((lead & 0xF8) == 0xF0) {
		length = 4;
		code = lead & 0x07;
	} else {
		return rune;
	}
	if (index + static_cast<size_t>(length) > value.size()) return rune;
	for (int i = 1; i < length; ++i) {
		const auto byte = static_cast<unsigned char>(value[index + i]);
		if (!continuation(byte)) return rune;
		code = (code << 6) | (byte & 0x3F);
	}
	if ((length == 2 && code < 0x80) || (length == 3 && code < 0x800) ||
	    (length == 4 && code < 0x10000) || code > 0x10FFFF ||
	    (code >= 0xD800 && code <= 0xDFFF)) return rune;
	rune.code = code;
	rune.bytes = length;
	return rune;
}

bool combining(char32_t code) {
	return (code >= 0x0300 && code <= 0x036F) || (code >= 0x0483 && code <= 0x0489) ||
	       (code >= 0x0591 && code <= 0x05BD) || (code >= 0x0610 && code <= 0x061A) ||
	       (code >= 0x064B && code <= 0x065F) || code == 0x0670 ||
	       (code >= 0x06D6 && code <= 0x06DC) || code == 0x0E31 ||
	       (code >= 0x0E34 && code <= 0x0E3A) || (code >= 0x1AB0 && code <= 0x1AFF) ||
	       (code >= 0x1DC0 && code <= 0x1DFF) || (code >= 0x20D0 && code <= 0x20FF) ||
	       (code >= 0xFE00 && code <= 0xFE0F) || (code >= 0xFE20 && code <= 0xFE2F) ||
	       (code >= 0xE0100 && code <= 0xE01EF) || code == 0x200D;
}

bool wide(char32_t code) {
	return (code >= 0x1100 && code <= 0x115F) || (code >= 0x2E80 && code <= 0xA4CF) ||
	       (code >= 0xAC00 && code <= 0xD7A3) || (code >= 0xF900 && code <= 0xFAFF) ||
	       (code >= 0xFE30 && code <= 0xFE4F) || (code >= 0xFF00 && code <= 0xFF60) ||
	       (code >= 0xFFE0 && code <= 0xFFE6) || (code >= 0x1F300 && code <= 0x1FAFF) ||
	       (code >= 0x20000 && code <= 0x3FFFD);
}

int runeWidth(char32_t code) {
	if (code == 0 || code < 0x20 || (code >= 0x7F && code < 0xA0)) return 0;
	if (combining(code)) return 0;
	return wide(code) ? 2 : 1;
}

} // namespace

std::string sanitize(std::string_view value) {
	std::string result;
	result.reserve(value.size());
	for (size_t i = 0; i < value.size();) {
		const Rune rune = decode(value, i);
		const auto code = rune.code;
		if (code < 0x20 || (code >= 0x7F && code < 0xA0) ||
		    (code >= 0x202A && code <= 0x202E) ||
		    (code >= 0x2066 && code <= 0x2069) ||
		    (rune.bytes == 1 && static_cast<unsigned char>(value[i]) >= 0x80)) {
			result += '?';
		} else {
			result.append(value.substr(i, static_cast<size_t>(rune.bytes)));
		}
		i += static_cast<size_t>(rune.bytes);
	}
	return result;
}

int displayWidth(std::string_view value) {
	int width = 0;
	for (size_t i = 0; i < value.size();) {
		const Rune rune = decode(value, i);
		width += runeWidth(rune.code);
		i += static_cast<size_t>(std::max(1, rune.bytes));
	}
	return width;
}

std::string truncate(std::string_view value, int width, bool unicode) {
	if (width <= 0) return {};
	const std::string safe = sanitize(value);
	value = safe;
	if (displayWidth(value) <= width) return std::string(value);
	const int ellipsisWidth = unicode ? 1 : 3;
	if (width <= ellipsisWidth) return std::string(static_cast<size_t>(width), '.');
	const int target = width - ellipsisWidth;
	std::string result;
	int used = 0;
	for (size_t i = 0; i < value.size();) {
		const Rune rune = decode(value, i);
		const int runeColumns = runeWidth(rune.code);
		if (used + runeColumns > target) break;
		const int bytes = std::max(1, rune.bytes);
		result.append(value.substr(i, static_cast<size_t>(bytes)));
		used += runeColumns;
		i += static_cast<size_t>(bytes);
	}
	result += unicode ? "\xE2\x80\xA6" : "...";
	return result;
}

std::string padRight(std::string_view value, int width) {
	const int current = displayWidth(value);
	if (current >= width) return std::string(value);
	return std::string(value) + std::string(static_cast<size_t>(width - current), ' ');
}

std::string padLeft(std::string_view value, int width) {
	const int current = displayWidth(value);
	if (current >= width) return std::string(value);
	return std::string(static_cast<size_t>(width - current), ' ') + std::string(value);
}

std::string repeat(std::string_view unit, int count) {
	if (count <= 0 || unit.empty()) return {};
	std::string result;
	result.reserve(unit.size() * static_cast<size_t>(count));
	for (int i = 0; i < count; ++i) result += unit;
	return result;
}

std::string gauge(double percent, int width, bool unicode) {
	if (width <= 0) return {};
	if (!std::isfinite(percent) || percent < 0)
		return repeat(unicode ? "\xE2\x94\x80" : "-", width);
	const double value = std::clamp(percent, 0.0, 100.0);
	if (!unicode) {
		const int filled = static_cast<int>(std::lround(value * width / 100.0));
		return std::string(static_cast<size_t>(filled), '=') +
		       std::string(static_cast<size_t>(width - filled), '-');
	}
	static const char *const blocks[] = {"", "\xE2\x96\x8F", "\xE2\x96\x8E", "\xE2\x96\x8D",
	                                    "\xE2\x96\x8C", "\xE2\x96\x8B", "\xE2\x96\x8A",
	                                    "\xE2\x96\x89", "\xE2\x96\x88"};
	const double exact = value * width / 100.0;
	int full = static_cast<int>(exact);
	int eighths = static_cast<int>(std::lround((exact - full) * 8.0));
	if (eighths >= 8) {
		++full;
		eighths = 0;
	}
	full = std::min(full, width);
	std::string result;
	for (int i = 0; i < full; ++i) result += "\xE2\x96\x88";
	int cells = full;
	if (eighths > 0 && cells < width) {
		result += blocks[eighths];
		++cells;
	}
	for (int i = cells; i < width; ++i) result += "\xE2\x96\x91";
	return result;
}

std::vector<std::string> wrap(std::string_view value, int width) {
	std::vector<std::string> lines;
	if (width <= 0) return lines;
	std::string current;
	int currentWidth = 0;
	for (size_t i = 0; i < value.size();) {
		const Rune rune = decode(value, i);
		const int bytes = std::max(1, rune.bytes);
		if (rune.code == '\n') {
			lines.push_back(current);
			current.clear();
			currentWidth = 0;
			i += static_cast<size_t>(bytes);
			continue;
		}
		const int runeColumns = runeWidth(rune.code);
		if (currentWidth + runeColumns > width && !current.empty()) {
			const auto space = current.find_last_of(' ');
			if (space != std::string::npos && space > 0) {
				std::string rest = current.substr(space + 1);
				current.resize(space);
				lines.push_back(current);
				current = std::move(rest);
				currentWidth = displayWidth(current);
			} else {
				lines.push_back(current);
				current.clear();
				currentWidth = 0;
			}
		}
		current.append(value.substr(i, static_cast<size_t>(bytes)));
		currentWidth += runeColumns;
		i += static_cast<size_t>(bytes);
	}
	if (!current.empty()) lines.push_back(current);
	return lines;
}

std::string sparkline(const std::vector<double> &values, int width, bool unicode) {
	if (width <= 0) return {};
	static const char *const levels[] = {"\xE2\x96\x81", "\xE2\x96\x82", "\xE2\x96\x83",
	                                    "\xE2\x96\x84", "\xE2\x96\x85", "\xE2\x96\x86",
	                                    "\xE2\x96\x87", "\xE2\x96\x88"};
	static const char ascii[] = " .:-=+*#";
	const size_t start = values.size() > static_cast<size_t>(width)
	                         ? values.size() - static_cast<size_t>(width)
	                         : 0;
	std::string result;
	const int missing = width - static_cast<int>(values.size() - start);
	if (missing > 0) result += std::string(static_cast<size_t>(missing), ' ');
	for (size_t i = start; i < values.size(); ++i) {
		if (!std::isfinite(values[i]) || values[i] < 0) {
			result += unicode ? "\xC2\xB7" : "?";
			continue;
		}
		const double value = std::clamp(values[i], 0.0, 100.0) / 100.0;
		const int level = static_cast<int>(std::lround(value * 7.0));
		result += unicode ? levels[level] : std::string(1, ascii[level]);
	}
	return result;
}

} // namespace gtop::text
