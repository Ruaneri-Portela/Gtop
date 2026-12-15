/* Copyright 2026 Ruaneri Portela (ruaneriportela@outlook.com)

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

           http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace gtop::apple {

// IOReport energy channels declare their unit in the channel metadata
// ("nJ", "uJ", "mJ"). Returns how many nanojoules one count represents, or
// nullopt for a unit we do not know: guessing would turn a number into an
// invented measurement.
inline std::optional<double> nanoJoulesPerUnit(const std::string &unit) {
	if (unit == "nJ") return 1.0;
	if (unit == "uJ" || unit == "\xC2\xB5J") return 1'000.0; // µJ (UTF-8)
	if (unit == "mJ") return 1'000'000.0;
	return std::nullopt;
}

// Power in watts for an energy delta read over `seconds`. Negative deltas are
// counter resets, not negative power, so they are rejected.
inline std::optional<double> wattsFromEnergy(int64_t value, const std::string &unit,
                                            double seconds) {
	if (value < 0 || seconds <= 0.0) return std::nullopt;
	const auto factor = nanoJoulesPerUnit(unit);
	if (!factor) return std::nullopt;
	return static_cast<double>(value) * *factor / 1e9 / seconds;
}

} // namespace gtop::apple
