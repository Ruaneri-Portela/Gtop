#include "vendors.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

namespace {
struct NvidiaDevice {
	GpuDevice gpu;
	std::string index, uuid;
	std::string utilization, memoryUsed, memoryTotal, temperature, clock;
	std::string memoryUtilization, encoderUtilization, decoderUtilization;
	std::string powerDraw, powerLimit, memoryClock, fan, pcieGeneration, pcieWidth;
	std::string maxClock, maxMemoryClock;
};
struct PmonProcess {
	std::string index, pid, sm, fb, name, encoder, decoder;
};
struct Snapshot {
	std::vector<NvidiaDevice> devices;
	std::vector<std::vector<std::string>> computeApps;
	std::vector<PmonProcess> pmon;
};
Snapshot snapshot;

std::string command(const char *cmd, int timeoutSeconds = 3) {
	// nvidia-smi pmon pode bloquear em alguns drivers (Jetson); nunca deixe a
	// TUI presa esperando um comando externo.
	const std::string wrapped = "timeout -k 1 " + std::to_string(timeoutSeconds) +
	                            " " + cmd;
	FILE *pipe = popen(wrapped.c_str(), "r");
	if (!pipe) return {};
	char buffer[2048];
	std::string result;
	while (fgets(buffer, sizeof(buffer), pipe)) result += buffer;
	pclose(pipe);
	return result;
}

std::vector<std::string> csv(const std::string &line) {
	std::vector<std::string> fields;
	std::istringstream input(line);
	std::string field;
	while (std::getline(input, field, ',')) {
		const auto first = field.find_first_not_of(" \t");
		const auto last = field.find_last_not_of(" \t\r\n");
		fields.push_back(first == std::string::npos
		                     ? ""
		                     : field.substr(first, last - first + 1));
	}
	return fields;
}

std::string pciBus(const std::string &pci) {
	const auto colon = pci.find(':');
	if (colon == std::string::npos || pci.find(':', colon + 1) == std::string::npos) return pci;
	auto domain = pci.substr(0, colon);
	const auto first = domain.find_first_not_of('0');
	domain = first == std::string::npos ? "0" : domain.substr(first);
	std::string result = domain + pci.substr(colon);
	std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return std::tolower(c); });
	return result;
}

std::string apisFor(const std::string &pid) {
	const char *procRoot = std::getenv("GTOP_PROC_ROOT");
	std::ifstream maps((procRoot && *procRoot ? gtopfs::path(procRoot)
	                                          : gtopfs::path("/proc")) /
	                   pid / "maps");
	std::string result, line;
	while (std::getline(maps, line)) {
		const std::pair<const char *, const char *> libraries[] = {
			{"libvulkan", "Vulkan"}, {"libOpenCL", "OpenCL"},
			{"libGLX", "OpenGL"}, {"libGL.so", "OpenGL"}, {"libEGL", "EGL"},
			{"libcuda", "CUDA"}, {"libze_loader", "Level Zero"},
			{"vkd3d-proton", "Direct3D via VKD3D-Proton"},
			{"libvkd3d", "Direct3D via VKD3D"}, {"libdxvk", "Direct3D via DXVK"},
			{"d3d9.dll", "Direct3D via DXVK"}, {"d3d10.dll", "Direct3D via DXVK"},
			{"d3d11.dll", "Direct3D via DXVK"}, {"d3d12.dll", "Direct3D via VKD3D"}};
		for (const auto &entry : libraries) {
			if (line.find(entry.first) != std::string::npos &&
			    result.find(entry.second) == std::string::npos) {
				if (!result.empty()) result += ",";
				result += entry.second;
			}
		}
	}
	return result.empty() ? "N/A" : result;
}

const NvidiaDevice *findDevice(const GpuDevice &gpu) {
	for (const auto &device : snapshot.devices)
		if (pciBus(device.gpu.pci) == pciBus(gpu.pci)) return &device;
	return nullptr;
}
} // namespace

void refreshNvidiaData() {
	snapshot = {};
	const char *disabled = std::getenv("GTOP_DISABLE_NVIDIA_SMI");
	if (disabled && std::string(disabled) == "1") return;
	std::istringstream gpuRows(command(
		"nvidia-smi --query-gpu=index,pci.bus_id,name,pci.device_id,uuid,utilization.gpu,memory.used,memory.total,temperature.gpu,clocks.gr,utilization.memory,utilization.encoder,utilization.decoder,power.draw,power.limit,clocks.mem,fan.speed,pcie.link.gen.current,pcie.link.width.current --format=csv,noheader,nounits 2>/dev/null"));
	std::string row;
	while (std::getline(gpuRows, row)) {
		auto fields = csv(row);
		if (fields.size() < 10) continue;
		std::string vendorId = "0x10de", deviceId;
		if (fields[3].size() >= 10) {
			deviceId = "0x" + fields[3].substr(2, 4);
			vendorId = "0x" + fields[3].substr(6, 4);
		}
		auto field = [&](size_t index) {
			return fields.size() > index ? fields[index] : std::string("N/A");
		};
		snapshot.devices.push_back({{{}, fields[2], "nvidia-smi", "NVIDIA", fields[1],
		                             vendorId, deviceId},
		                            fields[0], fields[4], fields[5], fields[6], fields[7],
		                            fields[8], fields[9], field(10), field(11),
		                            field(12), field(13), field(14), field(15),
		                            field(16), field(17), field(18)});
	}
	// Query optional clock limits separately: unsupported fields must not break live discovery.
	if (!snapshot.devices.empty()) {
		std::istringstream limits(command("nvidia-smi --query-gpu=uuid,clocks.max.graphics,clocks.max.memory --format=csv,noheader,nounits 2>/dev/null"));
		while (std::getline(limits, row)) {
			const auto fields = csv(row);
			if (fields.size() != 3) continue;
			for (auto &device : snapshot.devices) if (device.uuid == fields[0]) {
				device.maxClock = fields[1]; device.maxMemoryClock = fields[2];
			}
		}
	}
	if (snapshot.devices.empty()) return;
	std::istringstream apps(command(
		"nvidia-smi --query-compute-apps=gpu_uuid,pid,process_name,used_memory --format=csv,noheader,nounits 2>/dev/null"));
	while (std::getline(apps, row)) snapshot.computeApps.push_back(csv(row));

	std::istringstream pmon(
		command("nvidia-smi pmon -c 1 -s um 2>/dev/null", 1));
	while (std::getline(pmon, row)) {
		if (row.empty() || row[0] == '#') continue;
		std::istringstream fields(row);
		PmonProcess process;
		std::string type, mem, jpg, ofa, ccpm;
		if (fields >> process.index >> process.pid >> type >> process.sm >> mem >>
		    process.encoder >> process.decoder >> jpg >> ofa >> process.fb >> ccpm >>
		    process.name)
			if (process.pid != "-") snapshot.pmon.push_back(process);
	}
}

std::vector<GpuDevice> discoverNvidiaGpus() {
	std::vector<GpuDevice> devices;
	for (const auto &entry : snapshot.devices) devices.push_back(entry.gpu);
	return devices;
}

bool hasMetric(const std::vector<gtop::Metric> &metrics, gtop::i18n::Text id) {
	const std::string label = gtop::i18n::tr(id);
	return std::any_of(metrics.begin(), metrics.end(),
	                   [&](const gtop::Metric &metric) { return metric.label == label; });
}

void nvidiaMetrics(const GpuDevice &gpu, std::vector<gtop::Metric> &metrics) {
	const auto device = findDevice(gpu);
	if (!device) {
		metrics.push_back({"nvidia-smi",
		                   gtop::i18n::tr(gtop::i18n::Text::LabelUnavailable)});
		return;
	}
	const double utilization = gtop::fmt::parsePercent(device->utilization);
	if (utilization >= 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelGpuNvml),
		                   gtop::fmt::percent(utilization), utilization});
	const double used = gtop::fmt::parsePercent(device->memoryUsed);
	const double total = gtop::fmt::parsePercent(device->memoryTotal);
	if (used >= 0 && total > 0 &&
	    !hasMetric(metrics, gtop::i18n::Text::LabelVram))
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelVram),
		                   gtop::fmt::ratio(used, total),
		                   gtop::fmt::clampPercent(used * 100.0 / total)});
	const double memoryBusy = gtop::fmt::parsePercent(device->memoryUtilization);
	if (memoryBusy >= 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemBus),
		                   gtop::fmt::percent(memoryBusy), memoryBusy});
	const double encoder = gtop::fmt::parsePercent(device->encoderUtilization);
	if (encoder >= 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelEncoder),
		                   gtop::fmt::percent(encoder), encoder});
	const double decoder = gtop::fmt::parsePercent(device->decoderUtilization);
	if (decoder >= 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelDecoder),
		                   gtop::fmt::percent(decoder), decoder});
	const double temperature = gtop::fmt::parsePercent(device->temperature);
	if (temperature > 0 && !hasMetric(metrics, gtop::i18n::Text::LabelTemp))
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
		                   gtop::fmt::celsius(temperature)});
	const double clock = gtop::fmt::parsePercent(device->clock);
	if (clock > 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelClock),
		                   gtop::fmt::mhz(clock)});
	const double maxClock = gtop::fmt::parsePercent(device->maxClock);
	if (maxClock > 0) metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMaxClock), gtop::fmt::mhz(maxClock)});
	const double maxMemoryClock = gtop::fmt::parsePercent(device->maxMemoryClock);
	if (maxMemoryClock > 0) metrics.push_back({"Max mem clock", gtop::fmt::mhz(maxMemoryClock)});
	const double memoryClock = gtop::fmt::parsePercent(device->memoryClock);
	if (memoryClock > 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemClock),
		                   gtop::fmt::mhz(memoryClock)});
	const double power = gtop::fmt::parsePercent(device->powerDraw);
	const double limit = gtop::fmt::parsePercent(device->powerLimit);
	if (power >= 0 && !hasMetric(metrics, gtop::i18n::Text::LabelPower)) {
		if (limit > 0)
			metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelPower),
				 gtop::fmt::fixed(power, 1) + "/" + gtop::fmt::fixed(limit, 1) + " W",
				 gtop::fmt::clampPercent(power * 100.0 / limit)});
		else
			metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelPower),
			                   gtop::fmt::watts(power)});
	}
	const double fan = gtop::fmt::parsePercent(device->fan);
	if (fan >= 0 && !hasMetric(metrics, gtop::i18n::Text::LabelFan))
		metrics.push_back(
			{gtop::i18n::tr(gtop::i18n::Text::LabelFan), gtop::fmt::percent(fan)});
	const double generation = gtop::fmt::parsePercent(device->pcieGeneration);
	const double width = gtop::fmt::parsePercent(device->pcieWidth);
	if (generation > 0 && width > 0)
		metrics.push_back({"PCIe", "Gen" + gtop::fmt::fixed(generation, 0) + " x" +
		                             gtop::fmt::fixed(width, 0)});
}

std::vector<NvidiaProcess> nvidiaProcesses(const GpuDevice &gpu) {
	std::vector<NvidiaProcess> processes;
	const auto device = findDevice(gpu);
	if (!device) return processes;
	for (const auto &fields : snapshot.computeApps) {
		if (fields.size() < 4 || fields[0] != device->uuid) continue;
		if (fields[1] == "[N/A]" || fields[1] == "N/A" || fields[1] == "-") continue;
		processes.push_back({fields[1], fields[2], fields[3], apisFor(fields[1])});
	}
	for (const auto &sample : snapshot.pmon) {
		if (sample.index != device->index) continue;
		auto existing = std::find_if(processes.begin(), processes.end(),
		                             [&](const NvidiaProcess &process) {
			                             return process.pid == sample.pid;
		                             });
		if (existing == processes.end()) {
			processes.push_back({sample.pid, sample.name,
			                     sample.fb == "-" ? "N/A" : sample.fb,
			                     apisFor(sample.pid),
			                     sample.sm == "-" ? "N/A" : sample.sm + "%",
			                     sample.encoder == "-" ? "N/A" : sample.encoder + "%",
			                     sample.decoder == "-" ? "N/A" : sample.decoder + "%"});
		} else {
			if (sample.sm != "-") existing->gpuPercent = sample.sm + "%";
			if (sample.fb != "-") existing->memoryMiB = sample.fb;
			if (sample.encoder != "-") existing->encoder = sample.encoder + "%";
			if (sample.decoder != "-") existing->decoder = sample.decoder + "%";
		}
	}
	return processes;
}
