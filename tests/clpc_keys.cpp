#include "apple/clpc_keys.hpp"

#include <cstdio>
#include <set>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
	if (!condition) {
		std::printf("FAIL: %s\n", what.c_str());
		++failures;
	}
}

const gtop::apple::ClpcReport *find(const std::vector<gtop::apple::ClpcReport> &reports,
                                   gtop::apple::ClpcRail rail) {
	for (const auto &report : reports) {
		if (report.rail == rail) return &report;
	}
	return nullptr;
}

void checkBundle(const std::string &bundle, int osMajor, uint64_t cpu, uint64_t gpu,
                 uint64_t ane, uint64_t dram, uint64_t dcs, uint64_t package) {
	const auto reports = gtop::apple::clpcEnergyReports(bundle, osMajor);
	check(reports.size() == 6, bundle + ": seis ralis");
	if (reports.size() != 6) return;
	struct Expected {
		gtop::apple::ClpcRail rail;
		uint64_t id;
		const char *name;
	};
	const Expected expected[] = {
	    {gtop::apple::ClpcRail::Cpu, cpu, bundle.c_str()},
	    {gtop::apple::ClpcRail::Gpu, gpu, bundle.c_str()},
	    {gtop::apple::ClpcRail::Ane, ane, bundle.c_str()},
	    {gtop::apple::ClpcRail::Dram, dram, bundle.c_str()},
	    {gtop::apple::ClpcRail::Dcs, dcs, bundle.c_str()},
	    {gtop::apple::ClpcRail::Package, package, bundle.c_str()},
	};
	std::set<uint64_t> ids;
	for (const auto &item : expected) {
		const auto *report = find(reports, item.rail);
		check(report != nullptr, bundle + ": rali presente");
		if (!report) continue;
		check(report->id == item.id, bundle + ": id do rali");
		check(ids.insert(report->id).second, bundle + ": ids únicos");
		check(report->name != nullptr && report->name[0] != '\0',
		      bundle + ": nome do rali");
	}
}

} // namespace

int main() {
	// Valores conferidos contra a tabela do macpow/macmon.
	checkBundle("com.apple.driver.AppleT6041CLPC", 27, 0x10'263cf1f0ull, 0x19'22e4cf59ull,
	            0x18'7849fb5cull, 0x1a'fe932624ull, 0x1b'8fc8575cull,
	            0x9'f70848a3ull);
	checkBundle("com.apple.driver.AppleT6050CLPC", 27, 0x10'd3ab60bbull, 0x19'27cd4ce5ull,
	            0x18'8c0f1c59ull, 0x1a'f3c81737ull, 0x1b'3d89affaull,
	            0x9'958cfda5ull);

	check(gtop::apple::clpcEnergyReports("com.apple.driver.AppleT6041CLPC", 26).empty(),
	      "macOS 26 não usa os índices do 27");
	check(gtop::apple::clpcEnergyReports("com.apple.driver.AppleT9999CLPC", 27).empty(),
	      "driver desconhecido");
	check(gtop::apple::clpcEnergyReports("", 27).empty(), "bundle vazio");

	if (failures == 0) std::printf("ClpcKeys: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
