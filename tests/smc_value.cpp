#include "apple/smc_value.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
	if (!condition) {
		std::printf("FAIL: %s\n", what.c_str());
		++failures;
	}
}

void checkNear(const std::optional<double> &value, double expected,
               const std::string &what) {
	check(value.has_value() && std::fabs(*value - expected) < 1e-9, what);
}

} // namespace

int main() {
	using gtop::apple::decodeSmcNumeric;
	using gtop::apple::smcType;

	float floatValue = 42.5f;
	uint8_t flt[4];
	std::memcpy(flt, &floatValue, sizeof(flt));
	checkNear(decodeSmcNumeric(smcType("flt "), flt, 4), 42.5, "flt");

	uint64_t ioftValue = static_cast<uint64_t>(42.5 * 65536.0);
	uint8_t ioft[8];
	std::memcpy(ioft, &ioftValue, sizeof(ioft));
	checkNear(decodeSmcNumeric(smcType("ioft"), ioft, 8), 42.5, "ioft");

	const uint8_t sp78[2] = {0x2a, 0x80}; // 42.5 em Q7.8
	checkNear(decodeSmcNumeric(smcType("sp78"), sp78, 2), 42.5, "sp78");

	const uint8_t fpe2[2] = {0x1c, 0x20}; // 1800 em Q14.2
	checkNear(decodeSmcNumeric(smcType("fpe2"), fpe2, 2), 1800.0, "fpe2");

	check(!decodeSmcNumeric(smcType("ui8 "), flt, 4), "tipo desconhecido");
	check(!decodeSmcNumeric(smcType("flt "), flt, 3), "payload curto");
	check(!decodeSmcNumeric(smcType("ioft"), ioft, 7), "ioft curto");
	check(!decodeSmcNumeric(smcType("sp78"), sp78, 1), "sp78 curto");

	if (failures == 0) std::printf("SmcValue: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
