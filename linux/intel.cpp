#include "vendors.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"
#include "filesystem.hpp"

#include <fstream>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <map>
#include <sstream>
#include <cstdlib>
#include <cstdint>
#include <string>

namespace {
std::string read(const gtopfs::path &path) {
	std::ifstream file(path);
	std::string value;
	std::getline(file, value);
	return value;
}

double number(const std::string &value) {
	try {
		return value.empty() ? -1.0 : std::stod(value);
	} catch (...) {
		return -1.0;
	}
}

double temperature(const gtopfs::path &device) {
	std::error_code ec;
	for (gtopfs::directory_iterator it(device / "hwmon", ec), end; it != end;
	     it.increment(ec)) {
		const double value = number(read(it->path() / "temp1_input"));
		if (value > 0) return value / 1000.0;
	}
	return -1.0;
}
// i915 debugfs is an optional read-only fallback for older kernels.
gtopfs::path debugRoot(const GpuDevice &gpu) {
	const auto card = gpu.cardPath.filename().string();
	if (card.rfind("card", 0) != 0 || card.size() <= 4) return {};
	const char *root = std::getenv("GTOP_SYSFS_ROOT");
	return gtopfs::path(root && *root ? root : "/sys") / "kernel/debug/dri" / card.substr(4);
}
double debugFrequency(const gtopfs::path &root, const std::string &key) {
	if (root.empty()) return -1;
	for (const char *file : {"i915_frequency_info", "gt0/rps_frequency_info"}) {
		std::ifstream input(root / file);
		std::string line;
		while (std::getline(input, line)) {
			if (line.rfind(key, 0) != 0) continue;
			std::istringstream row(line.substr(key.size()));
			double value = -1; std::string unit;
			if (row >> value >> unit && unit == "MHz" && value > 0 && value < 10000) return value;
		}
	}
	return -1;
}
double readCounter(const gtopfs::path &path) {
	const double value = number(read(path));
	return std::isfinite(value) && value >= 0 ? value : -1;
}
} // namespace

void intelMetrics(const GpuDevice &gpu, std::vector<gtop::Metric> &metrics) {
	if (gpu.path.empty()) {
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelTelemetry),
		                   gtop::i18n::tr(gtop::i18n::Text::LabelVulkanOnly)});
		return;
	}
	std::string busy = read(gpu.path / "gpu_busy_percent");
	if (busy.empty()) busy = read(gpu.path / "gt_busy");
	std::string frequency = read(gpu.path / "gt_cur_freq_mhz");
	std::string frequencyUnit = "MHz";
	if (frequency.empty()) {
		frequency = read(gpu.path / "gt_cur_freq");
		frequencyUnit = "driver units";
	}
	const double busyValue = gtop::fmt::parsePercent(busy);
	if (busyValue >= 0 && std::none_of(metrics.begin(), metrics.end(), [](const gtop::Metric &m) { return m.label == gtop::i18n::tr(gtop::i18n::Text::LabelGpu); }))
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelGtBusy),
		                   gtop::fmt::percent(busyValue), busyValue});
	const auto has = [&](gtop::i18n::Text id) {
		const std::string label = gtop::i18n::tr(id);
		for (const auto &metric : metrics)
			if (metric.label == label) return true;
		return false;
	};
	if (!frequency.empty() && frequencyUnit == "MHz" && !has(gtop::i18n::Text::LabelFrequency))
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelFrequency),
		                   frequency + " " + frequencyUnit});
	const auto debug = debugRoot(gpu);
	if (!has(gtop::i18n::Text::LabelFrequency)) {
		double actual = debugFrequency(debug, "Actual freq:");
		if (actual < 0) actual = debugFrequency(debug, "actual GPU freq:");
		if (actual > 0) metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelFrequency), gtop::fmt::mhz(actual)});
	}
	for (const auto &entry : std::vector<std::pair<const char *, const char *>>{
		{"gt_RPn_freq_mhz", "Min hardware clock"}, {"gt_RP0_freq_mhz", "Max hardware clock"},
		{"gt_RP1_freq_mhz", "Efficient clock"}, {"gt_boost_freq_mhz", "Boost clock"}}) {
		double mhz = gpu.cardPath.empty() ? -1 : readCounter(gpu.cardPath / entry.first);
		if (mhz < 0) mhz = readCounter(gpu.path / entry.first);
		if (mhz > 0) metrics.push_back({entry.second, gtop::fmt::mhz(mhz)});
	}
	// RC6 is measured low-power residency, not the inverse of GPU utilization.
	using Clock = std::chrono::steady_clock;
	static std::map<std::string, std::pair<double, Clock::time_point>> previous;
	double rc6 = -1;
	if (!gpu.cardPath.empty()) rc6 = readCounter(gpu.cardPath / "power/rc6_residency_ms");
	if (rc6 < 0) rc6 = readCounter(gpu.path / "power/rc6_residency_ms");
	if (rc6 >= 0) {
		const auto now = Clock::now();
		const auto old = previous.find(gpu.pci);
		if (old != previous.end() && rc6 >= old->second.first) {
			const double elapsed = std::chrono::duration<double, std::milli>(now - old->second.second).count();
			if (elapsed > 0) {
				const double residency = (rc6 - old->second.first) * 100.0 / elapsed;
				if (residency <= 105.0) metrics.push_back({"RC6 residency", gtop::fmt::percent(residency), gtop::fmt::clampPercent(residency), true});
			}
		}
		previous[gpu.pci] = {rc6, now};
	} else previous.erase(gpu.pci);
	// GEM objects are allocation totals, not physical VRAM occupancy.
	if (!debug.empty()) {
		std::ifstream objects(debug / "i915_gem_objects");
		uint64_t count = 0, bytes = 0;
		std::string objectsWord, bytesWord;
		if (objects >> count >> objectsWord >> bytes >> bytesWord &&
		    objectsWord == "objects," && bytesWord == "bytes") {
			metrics.push_back({"GEM allocated", gtop::fmt::mib(static_cast<double>(bytes) / 1048576.0)});
			metrics.push_back({"GEM objects", std::to_string(count)});
		}
	}
	const double temp = temperature(gpu.path);
	if (temp > 0 && !has(gtop::i18n::Text::LabelTemp))
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
		                   gtop::fmt::celsius(temp)});
}
