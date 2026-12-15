#include "vendors.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"
#include "filesystem.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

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
} // namespace

std::vector<GpuDevice> discoverJetsonGpus() {
	std::vector<GpuDevice> devices;
	std::error_code ec;
	const char *configuredRoot = std::getenv("GTOP_SYSFS_ROOT");
	const gtopfs::path root = (configuredRoot && *configuredRoot
	                              ? gtopfs::path(configuredRoot)
	                              : gtopfs::path("/sys")) /
	                         "class/devfreq";
	for (gtopfs::directory_iterator it(root, ec), end; it != end; it.increment(ec)) {
		const auto nodeName = it->path().filename().string();
		const auto name = read(it->path() / "name");
		if (nodeName.find("gpu") == std::string::npos &&
		    name.find("gpu") == std::string::npos &&
		    name.find("GPU") == std::string::npos)
			continue;
		devices.push_back({it->path(),
		                   "NVIDIA Jetson GPU (" +
			                   (name.empty() ? nodeName : name) + ")",
		                   "nvgpu", "NVIDIA", "devfreq:" + nodeName, "0x10de", {}});
	}
	return devices;
}

void jetsonMetrics(const GpuDevice &gpu, std::vector<gtop::Metric> &metrics) {
	const double load = number(read(gpu.path / "load"));
	const double frequency = number(read(gpu.path / "cur_freq"));
	const double maximum = number(read(gpu.path / "max_freq"));
	if (load >= 0) {
		// devfreq publica load na escala 0..1000.
		const double percent = gtop::fmt::clampPercent(load / 10.0);
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelLoad),
		                   gtop::fmt::fixed(load, 0) + "/1000", percent});
	}
	if (frequency > 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelFrequency),
		                   gtop::fmt::hz(frequency)});
	if (maximum > 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMaxClock),
		                   gtop::fmt::hz(maximum)});
}
