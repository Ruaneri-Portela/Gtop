#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace gtop::fmt {

inline std::string na() { return "N/A"; }

inline std::string fixed(double value, int precision = 1) {
	char buffer[64];
	std::snprintf(buffer, sizeof(buffer), "%.*f", precision, value);
	return buffer;
}

inline double clampPercent(double value) {
	return std::clamp(value, 0.0, 100.0);
}

inline std::string percent(double value, int precision = 1) {
	if (value < 0 || !std::isfinite(value)) return na();
	return fixed(clampPercent(value), precision) + "%";
}

inline std::string integer(long long value) { return std::to_string(value); }

// Value is in MiB.
inline std::string mib(double value) {
	if (value < 0 || !std::isfinite(value)) return na();
	if (value >= 1024.0) return fixed(value / 1024.0, 1) + " GiB";
	return fixed(value, 0) + " MiB";
}

// Used and total are in MiB.
inline std::string ratio(double used, double total) {
	if (!std::isfinite(used) || !std::isfinite(total) || used < 0 || total <= 0) return na();
	if (total >= 1024.0)
		return fixed(used / 1024.0, 1) + "/" + fixed(total / 1024.0, 1) + " GiB";
	return fixed(used, 0) + "/" + fixed(total, 0) + " MiB";
}

inline std::string hz(double value) {
	if (value <= 0 || !std::isfinite(value)) return na();
	if (value >= 1e9) return fixed(value / 1e9, 2) + " GHz";
	if (value >= 1e6) return fixed(value / 1e6, 0) + " MHz";
	if (value >= 1e3) return fixed(value / 1e3, 0) + " kHz";
	return fixed(value, 0) + " Hz";
}

inline std::string mhz(double value) {
	if (value <= 0 || !std::isfinite(value)) return na();
	return fixed(value, 0) + " MHz";
}

inline std::string watts(double value) {
	if (value < 0 || !std::isfinite(value)) return na();
	return fixed(value, value < 10 ? 3 : 2) + " W";
}

inline std::string celsius(double value) {
	if (value <= 0 || !std::isfinite(value)) return na();
	return fixed(value, 0) + " C";
}

// Parses "42.5%", "42.5" or "N/A"; negative means unavailable.
inline double parsePercent(const std::string &text) {
	if (text.empty() || text == "N/A") return -1.0;
	char *end = nullptr;
	const double value = std::strtod(text.c_str(), &end);
	if (end == text.c_str() || !std::isfinite(value)) return -1.0;
	return value;
}

} // namespace gtop::fmt
