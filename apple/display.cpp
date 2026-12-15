#include "gpu.hpp"
#include "npu.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"
#include "core/provider.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

constexpr double kMiB = 1024.0 * 1024.0;

std::string joinApis(const GPUActivities &activity) {
	std::unordered_set<std::string> seen;
	std::string result;
	for (const auto &usage : activity.usage) {
		if (!seen.insert(usage.api).second) continue;
		if (!result.empty()) result += ",";
		result += usage.api;
	}
	return result.empty() ? "N/A" : result;
}

} // namespace

class MacProvider final : public gtop::GpuProvider {
public:
	gtop::Sample sample() override {
		gtop::Sample result;
		result.platform = "macOS";
		auto &gpus = ioGPU_.get_gpus();
		if (gpus.empty())
			result.messages.push_back(
				gtop::i18n::tr(gtop::i18n::Text::MessageNoIoAccelerator));
		for (auto &gpu : gpus) {
			gpu.refresh();
			const auto &stats = gpu.get_statistics();
			const auto &activities = gpu.get_activities();

			gtop::GpuInfo info;
			info.name = gpu.get_name();
			if (gpu.get_core_count() > 0)
				info.name += " (" + std::to_string(gpu.get_core_count()) + " cores)";
			info.vendor = "Apple";
			info.driver = "IOKit / AGX";
			info.technology = "Metal / IOAccelerator";
			info.processSource = gtop::i18n::tr(gtop::i18n::Text::SourceIogpu);

			const auto utilization = [](int64_t value) {
				return value < 0 ? -1.0 : gtop::fmt::clampPercent(static_cast<double>(value));
			};
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelDevice),
			     gtop::fmt::percent(static_cast<double>(stats.device_utilization)),
				 utilization(stats.device_utilization)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelRenderer),
			     gtop::fmt::percent(static_cast<double>(stats.renderer_utilization)),
				 utilization(stats.renderer_utilization)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelTiler),
			     gtop::fmt::percent(static_cast<double>(stats.tiler_utilization)),
				 utilization(stats.tiler_utilization)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelFreq),
			     gtop::fmt::mhz(stats.gpu_frequency / 1e6)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelVoltage),
			     gtop::fmt::fixed(stats.gpu_voltage / 1000.0, 2) + " V"});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelPower),
			     gtop::fmt::watts(stats.milliwatts / 1000.0)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
			     gtop::fmt::celsius(stats.temp_c)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelSysMem),
			     gtop::fmt::mib(stats.alloc_system_memory / kMiB)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelInUse),
			     gtop::fmt::mib(stats.in_use_system_memory / kMiB)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelDriver),
			     gtop::fmt::mib(stats.in_use_system_memory_driver / kMiB)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelPbAlloc),
			     gtop::fmt::mib(stats.allocated_pb_size / kMiB)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelTiled),
			     gtop::fmt::mib(stats.tiled_scene_bytes / kMiB)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelSplits),
			     std::to_string(stats.split_scene_count)});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelRecoveries),
			     std::to_string(stats.recovery_count)});

			using ActivityEntry =
				std::pair<const pid_t, std::tuple<GPUActivities, uint64_t, double>>;
			std::vector<const ActivityEntry *> sorted;
			sorted.reserve(activities.size());
			for (const auto &entry : activities) sorted.push_back(&entry);
			std::sort(sorted.begin(), sorted.end(),
			          [](const ActivityEntry *left, const ActivityEntry *right) {
				          return std::get<2>(left->second) > std::get<2>(right->second);
			          });
			for (const auto *entry : sorted) {
				const auto &[pid, values] = *entry;
				const auto &activity = std::get<0>(values);
				const double percentage = std::get<2>(values);
				gtop::ProcessRow row;
				row.pid = std::to_string(pid);
				row.name = activity.name;
				row.gpu = gtop::fmt::percent(percentage);
				row.usage = percentage;
				row.engines = "GPU";
				row.api = joinApis(activity);
				row.memory = "N/A";
				info.processes.push_back(std::move(row));
			}

			result.gpus.push_back(std::move(info));
		}

		if (const auto watts = npu_.power())
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelNeuralEngine),
			     gtop::fmt::watts(*watts)});
		else
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelNeuralEngine), "N/A"});
		return result;
	}

private:
	IOGPU ioGPU_;
	AppleNPU npu_;
};

std::unique_ptr<gtop::GpuProvider> gtop::createPlatformProvider() {
	return std::make_unique<MacProvider>();
}
