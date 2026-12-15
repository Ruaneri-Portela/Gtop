#include "vendors.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"
#include "filesystem.hpp"

#include <fstream>
#include <algorithm>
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
	const double temp = temperature(gpu.path);
	if (temp > 0 && !has(gtop::i18n::Text::LabelTemp))
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
		                   gtop::fmt::celsius(temp)});
}
