#include "apple/energy.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
	if (!condition) {
		std::printf("FAIL: %s\n", what.c_str());
		++failures;
	}
}

void checkNear(double value, double expected, const std::string &what) {
	check(std::fabs(value - expected) < 1e-9, what);
}

} // namespace

int main() {
	using gtop::apple::nanoJoulesPerUnit;
	using gtop::apple::wattsFromEnergy;

	checkNear(*nanoJoulesPerUnit("nJ"), 1.0, "nJ");
	checkNear(*nanoJoulesPerUnit("uJ"), 1e3, "uJ");
	checkNear(*nanoJoulesPerUnit("\xC2\xB5J"), 1e3, "µJ");
	checkNear(*nanoJoulesPerUnit("mJ"), 1e6, "mJ");
	check(!nanoJoulesPerUnit("J"), "J desconhecido");
	check(!nanoJoulesPerUnit(""), "unidade vazia");

	checkNear(*wattsFromEnergy(1'000'000'000, "nJ", 1.0), 1.0, "1e9 nJ em 1 s");
	checkNear(*wattsFromEnergy(1'000, "mJ", 1.0), 1.0, "1000 mJ em 1 s");
	checkNear(*wattsFromEnergy(2'000'000, "uJ", 2.0), 1.0, "2e6 uJ em 2 s");
	check(!wattsFromEnergy(100, "nJ", 0.0), "segundos zero");
	check(!wattsFromEnergy(-5, "nJ", 1.0), "delta negativo");
	check(!wattsFromEnergy(5, "kJ", 1.0), "unidade desconhecida");

	if (failures == 0) std::printf("Energy: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
