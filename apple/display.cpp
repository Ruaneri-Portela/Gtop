#include "clpc.hpp"
#include "gpu.hpp"
#include "npu.hpp"
#include "process_scan.hpp"
#include "smc.hpp"

#include "core/api.hpp"
#include "core/gpu_arch.hpp"
#include "core/format.hpp"
#include "core/i18n.hpp"
#include "core/provider.hpp"

#include <libproc.h>
#include <mach/mach.h>
#include <mach/vm_statistics.h>
#include <sys/sysctl.h>

#include <algorithm>
#include <memory>
#include <optional>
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

// Memória unificada do sistema: total do sysctl e usada pela mesma conta do
// btop (Apache-2.0), já que a GPU compartilha a RAM com a CPU.
struct MemoryUsage {
	double totalMiB = 0;
	double usedMiB = -1;
};

MemoryUsage unifiedMemory() {
	MemoryUsage result;
	int64_t total = 0;
	size_t length = sizeof(total);
	if (sysctlbyname("hw.memsize", &total, &length, nullptr, 0) == 0 && total > 0)
		result.totalMiB = static_cast<double>(total) / kMiB;

	mach_port_t host = mach_host_self();
	vm_size_t pageSize = 0;
	if (host_page_size(host, &pageSize) != KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), host);
		return result;
	}
	vm_statistics64_data_t stats{};
	mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
	const auto status = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&stats, &count);
	mach_port_deallocate(mach_task_self(), host);
	if (status != KERN_SUCCESS) return result;

	int64_t pages = static_cast<int64_t>(stats.active_count) +
	                static_cast<int64_t>(stats.inactive_count) +
	                static_cast<int64_t>(stats.wire_count) +
	                static_cast<int64_t>(stats.speculative_count) +
	                static_cast<int64_t>(stats.compressor_page_count) -
	                static_cast<int64_t>(stats.purgeable_count) -
	                static_cast<int64_t>(stats.external_page_count);
	if (pages < 0) pages = 0;
	result.usedMiB = static_cast<double>(pages) * pageSize / kMiB;
	return result;
}

std::string processMemory(pid_t pid) {
	struct proc_taskinfo info {};
	if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &info, sizeof(info)) ==
	        static_cast<int>(sizeof(info)) &&
	    info.pti_resident_size > 0)
		return gtop::fmt::mib(static_cast<double>(info.pti_resident_size) / kMiB);
	return "N/A";
}

std::string joinFans(const std::vector<double> &fans) {
	std::string result;
	for (double rpm : fans) {
		if (!result.empty()) result += ", ";
		result += gtop::fmt::fixed(rpm, 0) + " RPM";
	}
	return result;
}

} // namespace

class MacProvider final : public gtop::GpuProvider {
public:
	gtop::Sample sample() override {
		gtop::Sample result;
		result.platform = "macOS";

		const ClpcRails rails = clpc_.sample();
		const SmcTemperatures temperatures = smc_.temperatures();
		const std::vector<double> fans = smc_.fanRpm();
		const MemoryUsage memory = unifiedMemory();

		auto &gpus = ioGPU_.get_gpus();
		if (gpus.empty())
			result.messages.push_back(
				gtop::i18n::tr(gtop::i18n::Text::MessageNoIoAccelerator));

		// Processos que carregaram uma API de GPU mas não aparecem como
		// clientes do IOGPU (OpenCL, por exemplo) completam a lista.
		std::unordered_set<pid_t> knownPids;
		std::unordered_set<const GPU *> refreshed;
		for (auto &gpu : gpus)
			if (gpu.refresh()) refreshed.insert(&gpu);
		for (auto &gpu : gpus)
			if (refreshed.count(&gpu)) for (const auto &entry : gpu.get_activities())
				knownPids.insert(entry.first);
		const auto &apiProcesses = apiScanner_.refresh(knownPids);

		bool firstGpu = true;
		for (auto &gpu : gpus) {
			if (!refreshed.count(&gpu)) continue;
			const auto &stats = gpu.get_statistics();
			const auto &activities = gpu.get_activities();

			gtop::GpuInfo info;
			info.name = gpu.get_name();
			if (gpu.get_core_count() > 0)
				info.name += " (" + std::to_string(gpu.get_core_count()) + " cores)";
			info.vendor = gtop::gpu::vendor(info.name + " " + gpu.get_driver());
			if (info.vendor.empty()) info.vendor = "Unknown";
			info.architecture = gtop::gpu::architecture(info.vendor, info.name + " " + gpu.get_driver());
			const bool appleGpu = info.vendor == "Apple";
			info.driver = "IOKit / " + gpu.get_driver();
			if (!gpu.get_io_path().empty()) info.adapterId = "IOKit:" + gpu.get_io_path();
			info.technology = "Metal / IOAccelerator";
			info.processSource = gtop::i18n::tr(gtop::i18n::Text::SourceIogpu);

			const auto utilization = [](int64_t value) {
				return value < 0 ? -1.0 : gtop::fmt::clampPercent(static_cast<double>(value));
			};
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelDevice),
			     gtop::fmt::percent(static_cast<double>(stats.device_utilization)),
				 utilization(stats.device_utilization)});
			if (appleGpu) {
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
				{gtop::i18n::tr(gtop::i18n::Text::LabelMaxClock),
			     gpu.get_max_frequency() > 0
			         ? gtop::fmt::mhz(gpu.get_max_frequency() / 1e6)
			         : "N/A"});
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelVoltage),
			     stats.gpu_voltage >= 0 ? gtop::fmt::fixed(stats.gpu_voltage / 1000.0, 2) + " V" : "N/A"});

			std::optional<double> gpuWatts;
			if (stats.milliwatts >= 0)
				gpuWatts = static_cast<double>(stats.milliwatts) / 1000.0;
			else if (rails.gpu)
				gpuWatts = rails.gpu;
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelPower),
			     gpuWatts ? gtop::fmt::watts(*gpuWatts) : "N/A"});

			const double temperature =
			    stats.temp_c > 0.0 ? stats.temp_c : temperatures.gpu.value_or(0.0);
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
			     gtop::fmt::celsius(temperature)});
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
				{gtop::i18n::tr(gtop::i18n::Text::LabelUnifiedMem),
			     gtop::fmt::ratio(memory.usedMiB, memory.totalMiB),
			     memory.totalMiB > 0 && memory.usedMiB >= 0
			         ? gtop::fmt::clampPercent(memory.usedMiB * 100.0 /
			                                   memory.totalMiB)
			         : -1.0});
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

			} else {
				// Intel Macs: IOAccelerator driver statistics, not Apple SoC sensors.
				const bool intelGpu = info.vendor == "Intel";
				if (intelGpu && stats.gartUsed >= 0 && stats.gartSize > 0) {
					info.metrics.push_back({"GART aperture", gtop::fmt::ratio(stats.gartUsed / kMiB, stats.gartSize / kMiB), gtop::fmt::clampPercent(100.0 * stats.gartUsed / stats.gartSize)});
				}
				if (intelGpu && stats.sysMemUsed >= 0) info.metrics.push_back({"GPU system memory", gtop::fmt::mib(stats.sysMemUsed / kMiB)});
				else if (intelGpu && stats.in_use_system_memory >= 0) info.metrics.push_back({"GPU system memory", gtop::fmt::mib(stats.in_use_system_memory / kMiB)});
				if (stats.vramUsed >= 0 && stats.vramFree >= 0) {
					const double used = stats.vramUsed / kMiB;
					const double total = used + stats.vramFree / kMiB;
					if (total > 0) info.metrics.push_back({intelGpu ? "Driver graphics memory" : gtop::i18n::tr(gtop::i18n::Text::LabelVram), gtop::fmt::ratio(used, total), 100.0 * used / total});
				} else if (stats.vramUsed >= 0) {
					info.metrics.push_back({intelGpu ? "Driver graphics memory used" : "VRAM used", gtop::fmt::mib(stats.vramUsed / kMiB)});
				}
				if (stats.coreClockMHz > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelClock), gtop::fmt::mhz(stats.coreClockMHz)});
				if (stats.memoryClockMHz > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemClock), gtop::fmt::mhz(stats.memoryClockMHz)});
				if (stats.discreteTemp > 0 && stats.discreteTemp <= 150) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelTemp), gtop::fmt::celsius(stats.discreteTemp)});
				if (stats.fanRpm > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelFan), gtop::fmt::fixed(stats.fanRpm, 0) + " RPM"});
				if (stats.boardWatts > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelPower), gtop::fmt::watts(stats.boardWatts)});
			}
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
				row.api = gtop::api::canonicalList(joinApis(activity));
				row.engines = "N/A";
				row.memory = "N/A"; // process RSS is CPU memory, not GPU allocation
				info.processes.push_back(std::move(row));
			}

			if (firstGpu) {
				std::vector<const MacApiProcess *> extra;
				for (const auto &[pid, entry] : apiProcesses) {
					if (knownPids.count(pid) != 0) continue;
					extra.push_back(&entry);
				}
				// APIs de computação primeiro: é o caso que o IOGPU não cobre.
				const auto rank = [](const MacApiProcess &process) {
					if (process.apis.find("OpenCL") != std::string::npos) return 0;
					if (process.apis.find("CUDA") != std::string::npos) return 1;
					if (process.apis.find("Vulkan") != std::string::npos) return 2;
					if (process.apis.find("Level Zero") != std::string::npos) return 3;
					if (process.apis.find("OpenGL") != std::string::npos) return 4;
					return 5;
				};
				std::sort(extra.begin(), extra.end(),
				          [&](const MacApiProcess *left, const MacApiProcess *right) {
					          const int leftRank = rank(*left);
					          const int rightRank = rank(*right);
					          if (leftRank != rightRank) return leftRank < rightRank;
					          return left->pid < right->pid;
				          });
				for (const auto *entry : extra) {
					gtop::ProcessRow row;
					row.pid = std::to_string(entry->pid);
					row.name = entry->name;
					row.api = entry->apis;
					row.engines = "N/A";
					row.memory = "N/A"; // API loading does not prove GPU allocation
					row.gpu = "N/A";
					row.usage = -1.0;
					info.processes.push_back(std::move(row));
				}
				firstGpu = false;
			}

			result.gpus.push_back(std::move(info));
		}

		const auto aneWatts = rails.ane ? rails.ane : npu_.power();
		std::string neural = aneWatts ? gtop::fmt::watts(*aneWatts) : "N/A";
		if (temperatures.ane)
			neural += " \xC2\xB7 " + gtop::fmt::celsius(*temperatures.ane);
		result.system.push_back(
			{gtop::i18n::tr(gtop::i18n::Text::LabelNeuralEngine), neural});

		if (rails.cpu)
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelCpuPower),
			     gtop::fmt::watts(*rails.cpu)});
		if (rails.dram)
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelDramPower),
			     gtop::fmt::watts(*rails.dram)});
		if (rails.package)
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelPackagePower),
			     gtop::fmt::watts(*rails.package)});
		if (!fans.empty())
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelFan), joinFans(fans)});
		if (temperatures.soc)
			result.system.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelSocTemp),
			     gtop::fmt::celsius(*temperatures.soc)});
		return result;
	}

private:
	IOGPU ioGPU_;
	AppleNPU npu_;
	ClpcSampler clpc_;
	SmcConnection smc_;
	MacApiProcessScanner apiScanner_;
};

std::unique_ptr<gtop::GpuProvider> gtop::createPlatformProvider() {
	return std::make_unique<MacProvider>();
}
