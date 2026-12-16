#include "core/api.hpp"
#include "core/gpu_arch.hpp"
#include "core/format.hpp"
#include "core/i18n.hpp"
#include "core/provider.hpp"
#include "vendors.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <optional>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "filesystem.hpp"
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace fs = gtopfs;
using Clock = std::chrono::steady_clock;

fs::path configuredRoot(const char *variable, const char *fallback) {
	const char *value = std::getenv(variable);
	return value && *value ? fs::path(value) : fs::path(fallback);
}
fs::path sysRoot() { return configuredRoot("GTOP_SYSFS_ROOT", "/sys"); }
fs::path procRoot() { return configuredRoot("GTOP_PROC_ROOT", "/proc"); }

struct Client {
	std::string pid, name, engines, apis;
	double busy = -1, memoryMiB = -1;
	uint64_t engineNs = 0;
	std::map<std::string, uint64_t> engineTime;
	std::map<std::string, double> engineBusy;
	std::map<std::string, uint64_t> engineCapacity, cycles, totalCycles;
	std::map<std::string, double> resident, allocated, legacyMemory;
	Clock::time_point sampled = Clock::now();
};
using Clients = std::map<std::string, Client>;

struct CollectResult {
	Clients clients;
	std::map<std::string, double> engineBusy;
};

std::string read(const fs::path &p) {
	std::ifstream f(p);
	std::string s;
	std::getline(f, s);
	return s;
}

double number(const std::string &value) {
	try {
		const double result = value.empty() ? -1.0 : std::stod(value);
		return std::isfinite(result) ? result : -1.0;
	} catch (...) {
		return -1.0;
	}
}

double lastNumber(const std::string &value) {
	double result = -1;
	std::string token;
	std::istringstream input(value);
	while (input >> token) {
		try {
			size_t used = 0;
			const double parsed = std::stod(token, &used);
			if (used > 0) result = parsed;
		} catch (...) {
		}
	}
	return result;
}

struct HwmonValues {
	std::string temperature; // millidegrees Celsius
	std::string power;       // microwatts
	std::string powerCap;    // microwatts
	std::string energy;      // microjoules
	std::string fan;         // RPM
	std::string hotspot, memoryTemp, gfxClock, memClock, voltage, pwm, pwmMax;
	std::string energySource;
};

HwmonValues hwmonValues(const fs::path &device) {
	HwmonValues values;
	std::error_code ec;
	const fs::path hwmon = device / "hwmon";
	for (fs::directory_iterator it(hwmon, ec), end; it != end; it.increment(ec)) {
		auto take = [&](std::string &target, const char *name) {
			if (!target.empty()) return;
			target = read(it->path() / name);
		};
		take(values.temperature, "temp1_input");
		take(values.power, "power1_average");
		if (values.power.empty()) take(values.power, "power1_input");
		take(values.powerCap, "power1_cap");
		if (values.energy.empty()) {
			take(values.energy, "energy1_input");
			if (!values.energy.empty()) values.energySource = it->path().string();
		}
		take(values.fan, "fan1_input");
		take(values.gfxClock, "freq1_input");
		take(values.memClock, "freq2_input");
		take(values.voltage, "in0_input");
		take(values.pwm, "pwm1");
		take(values.pwmMax, "pwm1_max");
		for (int n = 1; n <= 8; ++n) {
			const auto stem = "temp" + std::to_string(n);
			const auto label = read(it->path() / (stem + "_label"));
			const auto temp = read(it->path() / (stem + "_input"));
			if (label == "junction" || label == "hotspot") values.hotspot = temp;
			if (label == "mem" || label == "memory") values.memoryTemp = temp;
			if (label == "edge") values.temperature = temp;
		}
	}
	return values;
}

double averagePower(const GpuDevice &gpu, const HwmonValues &values) {
	const double direct = number(values.power) / 1e6;
	if (direct >= 0) return direct;
	const double energy = number(values.energy);
	if (energy < 0) return -1;
	static std::map<std::string, std::pair<double, Clock::time_point>> previous;
	const auto now = Clock::now();
	const auto key = gpu.pci + ":" + values.energySource;
	const auto old = previous.find(key);
	double watts = -1;
	if (old != previous.end()) {
		const double seconds =
			std::chrono::duration<double>(now - old->second.second).count();
		if (seconds > 0 && energy >= old->second.first)
			watts = (energy - old->second.first) / 1e6 / seconds;
	}
	previous[key] = {energy, now};
	return watts;
}

double thermalZone(const std::string &needle) {
	std::error_code ec;
	const auto root = sysRoot() / "class/thermal";
	for (fs::directory_iterator it(root, ec), end; it != end; it.increment(ec)) {
		const auto path = it->path();
		if (path.filename().string().rfind("thermal_zone", 0) != 0) continue;
		const std::string type = read(path / "type");
		if (type.find(needle) == std::string::npos) continue;
		const double value = number(read(path / "temp")) / 1000.0;
		if (value > 0) return value;
	}
	return -1;
}

std::string clean(std::string s) {
	for (auto &c : s)
		if (c == '\0' || static_cast<unsigned char>(c) < 32) c = ' ';
	return s;
}

std::string pciBus(std::string s) {
	// NVML/SMI may use an eight-digit domain, sysfs uses four.
	const auto colon = s.find(':');
	if (colon == std::string::npos || s.find(':', colon + 1) == std::string::npos) return s;
	auto domain = s.substr(0, colon);
	const auto first = domain.find_first_not_of('0');
	domain = first == std::string::npos ? "0" : domain.substr(first);
	std::string result = domain + s.substr(colon);
	std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return std::tolower(c); });
	return result;
}

std::string lower(std::string s) {
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	return s;
}

std::vector<GpuDevice> discover() {
	std::vector<GpuDevice> result;
	std::error_code ec;
	// On Raspberry Pi 5 the display controller is exposed as a separate
	// vc4-drm card from the V3D 3D engine. It is part of the same SoC GPU,
	// not a second GPU; prefer the V3D node, which provides actual GPU metrics.
	bool hasV3d = false;
	for (fs::directory_iterator it(sysRoot() / "class/drm", ec), end; it != end;
	     it.increment(ec)) {
		const auto p = it->path();
		if (p.filename().string().rfind("card", 0) != 0 ||
		    p.filename().string().find('-') != std::string::npos ||
		    !fs::exists(p / "device"))
			continue;
		if (fs::read_symlink(p / "device/driver", ec).filename().string() == "v3d") {
			hasV3d = true;
			break;
		}
	}
	ec.clear();
	for (fs::directory_iterator it(sysRoot() / "class/drm", ec), end; it != end;
	     it.increment(ec)) {
		const auto p = it->path();
		if (p.filename().string().rfind("card", 0) != 0 ||
		    p.filename().string().find('-') != std::string::npos ||
		    !fs::exists(p / "device"))
			continue;
		const auto dev = p / "device";
		const std::string driver = fs::read_symlink(dev / "driver", ec).filename().string();
		const auto canonical = fs::canonical(dev, ec);
		if (hasV3d && driver == "vc4-drm") continue;
		// Nós de display do Tegra não são a GPU 3D.
		if (driver == "nv_platform") continue;
		if (driver == "drm" &&
		    canonical.string().find("host1x") != std::string::npos)
			continue;
		const auto vendorId = read(dev / "vendor");
		std::string vendor = (driver == "v3d" || driver == "vc4") ? "Broadcom"
		                     : driver == "vc4-drm"             ? "Broadcom"
		                     : vendorId == "0x8086"            ? "Intel"
		                     : vendorId == "0x10de"            ? "NVIDIA"
		                     : vendorId == "0x1002"            ? "AMD"
		                     : vendorId == "0x14e4"            ? "Broadcom"
		                                                      : vendorId;
		if (vendor.empty()) vendor = "Unknown";
		std::string name = read(dev / "product_name");
		if (name.empty()) {
			const std::string deviceId = read(dev / "device");
			name = vendor + (vendorId.empty() ? "" : " [" + vendorId + ":" + deviceId + "]") +
			       " GPU (" + (driver.empty() ? "driver unknown" : driver) + ")";
		}
		result.push_back({dev, name, driver, vendor, canonical.filename().string(),
		                  vendorId, read(dev / "device"), p});
	}
	const auto jetson = discoverJetsonGpus();
	const auto hasNvidia = [&] {
		return std::any_of(result.begin(), result.end(),
		                   [](const GpuDevice &gpu) { return gpu.vendor == "NVIDIA"; });
	};
	// WSL and some proprietary-driver setups expose NVIDIA only through NVML,
	// without a corresponding card node in /sys/class/drm. No Tegra, o nó
	// devfreq/nvgpu é mais informativo que o nvidia-smi.
	if (jetson.empty()) {
		for (const auto &gpu : discoverNvidiaGpus()) {
			const auto exists = std::find_if(result.begin(), result.end(),
			                                [&](const GpuDevice &item) {
				                                return item.vendor == "NVIDIA" &&
				                                       pciBus(item.pci) == pciBus(gpu.pci);
			                                });
			if (exists == result.end()) result.push_back(gpu);
		}
	}
	if (!hasNvidia()) result.insert(result.end(), jetson.begin(), jetson.end());
	// Vulkan physical-device enumeration supplements missing Linux DRM nodes,
	// notably WSL's Intel D3D12 adapter. Ignore CPU/software implementations.
	for (const auto &gpu : discoverVulkanGpus()) {
		if (gpu.vendor == "NVIDIA" && !jetson.empty() && hasNvidia()) continue;
		const auto exists = std::find_if(result.begin(), result.end(),
		                                [&](const GpuDevice &item) {
			                                return (!gpu.vendorId.empty() &&
			                                        lower(item.vendorId) == lower(gpu.vendorId) &&
			                                        lower(item.deviceId) == lower(gpu.deviceId)) ||
			                                       (gpu.vendor == "NVIDIA" && item.driver == "nvgpu") ||
			                                       (gpu.vendor == "Broadcom" &&
			                                        item.vendor == "Broadcom" &&
			                                        (item.driver == "v3d" || item.driver == "vc4" ||
			                                         item.driver == "vc4-drm"));
		                                });
		if (exists == result.end()) result.push_back(gpu);
	}
	return result;
}

std::string apiFor(const fs::path &proc) {
	std::string apis;
	std::ifstream f(proc / "maps");
	std::string row;
	while (std::getline(f, row)) {
		auto add = [&](const char *lib, const char *api) {
			if (row.find(lib) != std::string::npos &&
			    apis.find(api) == std::string::npos) {
				if (!apis.empty()) apis += ",";
				apis += api;
			}
		};
		add("libvulkan", "Vulkan");
		add("libOpenCL", "OpenCL");
		add("libGLX", "OpenGL");
		add("libGL.so", "OpenGL");
		add("libEGL", "EGL");
		add("libcuda", "CUDA");
		add("libnvidia-ml", "NVML");
		add("libze", "oneAPI");
		add("libze_loader", "Level Zero");
		add("libvkd3d", "Direct3D via VKD3D");
		add("libdxvk", "Direct3D via DXVK");
		add("vkd3d-proton", "Direct3D via VKD3D-Proton");
		add("d3d9.dll", "Direct3D via DXVK");
		add("d3d10.dll", "Direct3D via DXVK");
		add("d3d11.dll", "Direct3D via DXVK");
		add("d3d12.dll", "Direct3D via VKD3D");
	}
	return apis.empty() ? "N/A" : apis;
}

CollectResult collect(const GpuDevice &gpu) {
	Clients out;
	std::map<std::string, Client> clientsByDrmId;
	std::error_code ec;
	for (fs::directory_iterator p(procRoot(), ec), end; p != end; p.increment(ec)) {
		const auto pid = p->path().filename().string();
		if (pid.empty() || !std::all_of(pid.begin(), pid.end(), ::isdigit)) continue;
		std::ifstream comm(p->path() / "comm");
		std::string name;
		std::getline(comm, name);
		std::error_code fdError;
		for (fs::directory_iterator fd(p->path() / "fd", fdError), fend; fd != fend;
		     fd.increment(fdError)) {
			std::error_code linkError;
			const auto target = fs::read_symlink(fd->path(), linkError);
			if (linkError) continue;
			if (target.parent_path() != "/dev/dri") continue;
			bool nodeMatches = !gpu.cardPath.empty() && target.filename() == gpu.cardPath.filename();
			if (!nodeMatches && gpu.cardPath.empty()) nodeMatches = target.filename() == gpu.path.parent_path().filename();
			if (!nodeMatches && target.filename().string().rfind("renderD", 0) == 0) {
				std::error_code targetError, gpuError;
				const auto targetDevice = fs::canonical(
					sysRoot() / "class/drm" / target.filename() / "device", targetError);
				const auto gpuDevice = fs::canonical(gpu.path, gpuError);
				nodeMatches = !targetError && !gpuError && targetDevice == gpuDevice;
			}
			std::ifstream info(p->path() / "fdinfo" / fd->path().filename());
			std::string row, driver, pdev, drmClientId;
			bool hasEngineCounters = false;
			Client c;
			c.pid = pid;
			c.name = name;
			while (std::getline(info, row)) {
				std::istringstream fields(row);
				std::string key, value, unit;
				fields >> key >> value >> unit;
				if (key == "drm-driver:") driver = value;
				if (key == "drm-pdev:") pdev = value;
				if (key == "drm-client-id:") drmClientId = value;
				const auto suffix = [&](size_t prefix) { auto k = key.substr(prefix); if (!k.empty() && k.back() == ':') k.pop_back(); return k; };
				const auto unsignedValue = [&]() -> std::optional<uint64_t> {
					if (value.empty() || !std::all_of(value.begin(), value.end(), [](unsigned char ch){return std::isdigit(ch);})) return {};
					try { return std::stoull(value); } catch (...) { return {}; }
				};
				if (key.rfind("drm-engine-capacity-", 0) == 0) {
					const auto v = unsignedValue();
					if (v && *v > 0) c.engineCapacity[suffix(20)] = *v;
				} else if (key.rfind("drm-total-cycles-", 0) == 0) {
					if (auto v = unsignedValue()) c.totalCycles[suffix(17)] = *v;
				} else if (key.rfind("drm-cycles-", 0) == 0) {
					if (auto v = unsignedValue()) { c.cycles[suffix(11)] = *v; hasEngineCounters = true; }
				} else if (key.rfind("drm-engine-", 0) == 0 && unit == "ns") {
					hasEngineCounters = true;
					auto engine = key.substr(11);
					if (!engine.empty() && engine.back() == ':') engine.pop_back();
					try {
						const auto parsed = unsignedValue();
						if (!parsed) continue;
						const uint64_t nanoseconds = *parsed;
						c.engineNs += nanoseconds;
						c.engineTime[engine] += nanoseconds;
					} catch (...) {
					}
					if (!c.engines.empty()) c.engines += ",";
					c.engines += engine;
				}
				// Current DRM resident/total and legacy memory aliases must not
				// be summed together. The chosen figure is per-client, not VRAM.
				auto memory = [&](const char *prefix, std::map<std::string,double> &regions) {
					const std::string pre(prefix);
					if (key.rfind(pre, 0) != 0 || key.rfind("drm-total-cycles-", 0) == 0) return;
					const auto v = unsignedValue();
					if (!v) return;
					const double divisor = unit == "KiB" ? 1024.0 : unit == "MiB" ? 1.0 :
						(unit.empty() || unit == "B") ? 1048576.0 : 0.0;
					if (divisor > 0) regions[suffix(pre.size())] = static_cast<double>(*v) / divisor;
				};
				memory("drm-resident-", c.resident);
				memory("drm-memory-", c.legacyMemory);
				memory("drm-total-", c.allocated);
			}
			auto regions = c.resident;
			for (const auto &entry : c.legacyMemory) regions.emplace(entry);
			if (regions.empty()) regions = c.allocated;
			if (!regions.empty()) {
				c.memoryMiB = 0;
				for (const auto &entry : regions) c.memoryMiB += entry.second;
			}
			const bool jetsonEngineClient =
				gpu.driver == "nvgpu" && (driver == "tegra" || driver == "nvgpu") &&
				hasEngineCounters;
			if (!driver.empty() && driver != gpu.driver && !jetsonEngineClient) continue;
			if (!pdev.empty() && pciBus(pdev) != pciBus(gpu.pci)) continue;
			if (pdev.empty() && !nodeMatches && !jetsonEngineClient) continue;
			// Cliente só de display, sem engine nem memória, não agrega nada.
			if (!hasEngineCounters && c.memoryMiB < 0) continue;
			const auto clientKey =
				drmClientId.empty() ? "pid:" + pid + "/fd:" + fd->path().filename().string()
				                    : "drm-client:" + drmClientId;
			auto existing = clientsByDrmId.find(clientKey);
			if (existing == clientsByDrmId.end()) {
				clientsByDrmId.emplace(clientKey, std::move(c));
			} else {
				// fork()/dup() can expose the same DRM client to many processes.
				// Attribute it once to the oldest (lowest PID) visible process.
				try {
					if (std::stoull(pid) < std::stoull(existing->second.pid))
						existing->second = std::move(c);
				} catch (...) {
				}
			}
		}
	}
	// Delta each unique DRM client before grouping by PID. Opening/closing
	// a second client cannot inject its lifetime total into the next sample.
	static std::map<std::string, std::map<std::string, Client>> previousByDevice;
	auto &previous = previousByDevice[gpu.pci];
	const auto now = Clock::now();
	for (auto &[clientId, client] : clientsByDrmId) {
		const auto old = previous.find(clientId);
		if (old != previous.end()) {
			const double seconds = std::chrono::duration<double>(now - old->second.sampled).count();
			if (seconds > 0) {
				for (auto &[engine, ns] : client.engineTime) {
					const auto prev = old->second.engineTime.find(engine);
					if (prev == old->second.engineTime.end()) continue;
					if (ns < prev->second) { ns = prev->second; continue; }
					const double capacity = client.engineCapacity.count(engine) ? client.engineCapacity.at(engine) : 1;
					client.engineBusy[engine] = std::min(100.0, 100.0 * (ns - prev->second) / (seconds * 1e9 * capacity));
				}
				for (auto &[engine, cycles] : client.cycles) {
					if (client.engineBusy.count(engine)) continue;
					const auto p = old->second.cycles.find(engine), t = old->second.totalCycles.find(engine);
					const auto curr = client.totalCycles.find(engine);
					if (p == old->second.cycles.end() || t == old->second.totalCycles.end() || curr == client.totalCycles.end()) continue;
					if (cycles < p->second) { cycles = p->second; continue; }
					if (curr->second <= t->second) continue;
					const double capacity = client.engineCapacity.count(engine) ? client.engineCapacity.at(engine) : 1;
					client.engineBusy[engine] = std::min(100.0, 100.0 * (cycles - p->second) / (static_cast<double>(curr->second - t->second) * capacity));
				}
			}
		}
		client.sampled = now;
		auto &process = out[client.pid];
		if (process.pid.empty()) {
			process.pid = client.pid;
			process.name = client.name;
			process.apis = apiFor(procRoot() / client.pid);
		}
		if (client.memoryMiB >= 0) {
			if (process.memoryMiB < 0) process.memoryMiB = 0;
			process.memoryMiB += client.memoryMiB;
		}
		std::set<std::string> names;
		for (const auto &entry : client.engineTime) names.insert(entry.first);
		for (const auto &entry : client.cycles) names.insert(entry.first);
		for (const auto &engine : names) {
			if (process.engines.find(engine) == std::string::npos) {
				if (!process.engines.empty()) process.engines += ",";
				process.engines += engine;
			}
		}
		for (const auto &[engine, busy] : client.engineBusy)
			process.engineBusy[engine] += busy;
	}
	previous = std::move(clientsByDrmId);
	for (auto &[pid, process] : out) {
		(void)pid;
		for (auto &[engine, busy] : process.engineBusy) {
			busy = std::min(100.0, busy);
			process.busy = std::max(process.busy, busy);
		}
	}
	CollectResult result;
	result.clients = std::move(out);
	for (const auto &[pid, client] : result.clients) {
		(void)pid;
		for (const auto &[engine, busy] : client.engineBusy)
			result.engineBusy[engine] += busy;
	}
	for (auto &[engine, busy] : result.engineBusy) {
		(void)engine;
		busy = std::min(100.0, busy);
	}
	return result;
}

Clients collectApiProcesses() {
	Clients out;
	std::error_code ec;
	for (fs::directory_iterator p(procRoot(), ec), end; p != end; p.increment(ec)) {
		const auto pid = p->path().filename().string();
		if (pid.empty() || !std::all_of(pid.begin(), pid.end(), ::isdigit)) continue;
		Client client;
		client.pid = pid;
		std::ifstream comm(p->path() / "comm");
		std::getline(comm, client.name);
		// Ferramentas de diagnóstico não são clientes gráficos úteis.
		if (client.name == "nvidia-smi" || client.name == "vulkaninfo" ||
		    client.name == "Gtop")
			continue;
		client.apis = apiFor(p->path());
		if (client.apis != "N/A") {
			client.engines = "API only";
			out.emplace(pid, std::move(client));
		}
	}
	return out;
}

void appendClientRows(gtop::GpuInfo &info, const Clients &clients) {
	std::vector<const Client *> sorted;
	for (const auto &[pid, client] : clients) {
		(void)pid;
		sorted.push_back(&client);
	}
	std::sort(sorted.begin(), sorted.end(), [](const Client *a, const Client *b) {
		if (a->busy < 0 && b->busy < 0) return a->pid < b->pid;
		if (a->busy < 0) return false;
		if (b->busy < 0) return true;
		if (a->busy != b->busy) return a->busy > b->busy;
		return a->pid < b->pid;
	});
	for (const auto *client : sorted) {
		const auto &c = *client;
		gtop::ProcessRow row;
		row.pid = c.pid;
		row.name = clean(c.name);
		row.gpu = c.busy < 0 ? "N/A" : gtop::fmt::percent(c.busy);
		row.usage = c.busy;
		row.memory = c.memoryMiB < 0 ? "N/A" : gtop::fmt::mib(c.memoryMiB);
		row.api = gtop::api::canonicalList(c.apis);
		row.engines = c.engines.empty() || c.engines == "N/A" || c.engines == "API only"
		                  ? gtop::api::enginesForApi(row.api)
		                  : c.engines;
		info.processes.push_back(std::move(row));
	}
}

std::string technologyFor(const GpuDevice &gpu) {
	if (gpu.driver == "nvidia-smi") return "NVML/nvidia-smi";
	if (gpu.driver == "nvgpu") return "NVIDIA nvgpu/devfreq";
	if (gpu.driver.find("Vulkan") != std::string::npos) return "Vulkan";
	return "DRM";
}

std::string engineLabel(const std::string &engine) {
	if (engine == "render" || engine == "gr3d") return "3D";
	if (engine == "compute") return "Compute";
	if (engine == "copy") return "Copy";
	if (engine == "video") return "Decode";
	if (engine == "video-enhance") return "Video+";
	if (engine == "enc") return "Encode";
	if (engine == "dec") return "Decode";
	return engine;
}

int enginePriority(const std::string &engine) {
	if (engine == "3D") return 0;
	if (engine == "Compute") return 1;
	if (engine == "Copy") return 2;
	if (engine == "Decode") return 3;
	if (engine == "Encode") return 4;
	if (engine == "Video+") return 5;
	return 6;
}

void appendEngineTable(gtop::GpuInfo &info,
                       const std::map<std::string, double> &engineBusy) {
	std::vector<std::pair<std::string, double>> rows;
	for (const auto &[engine, busy] : engineBusy) {
		const std::string label = engineLabel(engine);
		const bool media = label == "Decode" || label == "Encode" || label == "Video+";
		if (busy < 0.05 && !media && label != "3D") continue;
		rows.emplace_back(label, busy);
	}
	if (rows.empty()) return;
	std::sort(rows.begin(), rows.end(), [](const auto &left, const auto &right) {
		const int leftPriority = enginePriority(left.first);
		const int rightPriority = enginePriority(right.first);
		if (leftPriority != rightPriority) return leftPriority < rightPriority;
		return left.second > right.second;
	});
	gtop::Table table;
	table.title = gtop::i18n::tr(gtop::i18n::Text::Engines);
	table.headers = {gtop::i18n::tr(gtop::i18n::Text::Engine),
	                 gtop::i18n::tr(gtop::i18n::Text::Busy),
	                 gtop::i18n::tr(gtop::i18n::Text::Engine),
	                 gtop::i18n::tr(gtop::i18n::Text::Busy)};
	for (size_t i = 0; i < rows.size(); i += 2) {
		std::vector<std::string> row = {rows[i].first, gtop::fmt::percent(rows[i].second)};
		if (i + 1 < rows.size()) {
			row.push_back(rows[i + 1].first);
			row.push_back(gtop::fmt::percent(rows[i + 1].second));
		} else {
			row.push_back("");
			row.push_back("");
		}
		table.rows.push_back(std::move(row));
	}
	info.tables.push_back(std::move(table));
}

// AMD DPM reports one frequency per line, with '*' on the active state.
// Never interpret the level index as MHz or treat a range limit as current.
double dpmClock(const fs::path &path, bool maximum) {
	std::ifstream input(path);
	std::string line;
	double result = -1;
	while (std::getline(input, line)) {
		const auto colon = line.find(':');
		if (colon == std::string::npos || (!maximum && line.find('*') == std::string::npos)) continue;
		std::istringstream row(line.substr(colon + 1));
		double mhz = -1;
		if (row >> mhz && std::isfinite(mhz) && mhz > 0 && mhz < 100000) {
			if (!maximum) return mhz;
			result = std::max(result, mhz);
		}
	}
	return result;
}
double intelClock(const GpuDevice &gpu, bool maximum) {
	if (gpu.vendor != "Intel") return -1;
	double result = -1;
	for (const auto &root : {gpu.cardPath, gpu.path}) {
		if (root.empty()) continue;
		for (const char *name : (maximum ?
			std::vector<const char *>{"gt_max_freq_mhz", "gt/gt0/rps_max_freq_mhz"} :
			std::vector<const char *>{"gt_act_freq_mhz", "gt_cur_freq_mhz", "gt/gt0/rps_act_freq_mhz", "gt/gt0/rps_cur_freq_mhz"})) {
			const double v = number(read(root / name));
			if (v >= 0) { result = std::max(result, v); break; }
		}
		// xe exposes per-GT actual frequency and configured upper bound.
		std::error_code ec;
		for (fs::directory_iterator tile(root, ec), end; tile != end; tile.increment(ec)) {
			if (tile->path().filename().string().rfind("tile", 0) != 0) continue;
			std::error_code inner;
			for (fs::directory_iterator gt(tile->path(), inner); gt != end; gt.increment(inner)) {
				if (gt->path().filename().string().rfind("gt", 0) != 0) continue;
				const double v = number(read(gt->path() / "freq0" / (maximum ? "max_freq" : "act_freq")));
				if (v >= 0) result = std::max(result, v);
			}
		}
	}
	return result;
}
double legacyClock(const GpuDevice &gpu, const std::string &label) {
	if (gpu.driver != "radeon" || gpu.cardPath.empty()) return -1;
	const auto card = gpu.cardPath.filename().string();
	if (card.rfind("card", 0) != 0) return -1;
	std::ifstream input(sysRoot() / "kernel/debug/dri" / card.substr(4) / "radeon_pm_info");
	std::string line;
	while (std::getline(input, line)) {
		if (line.rfind(label, 0) != 0) continue;
		std::istringstream row(line.substr(label.size()));
		double value; std::string unit;
		if (row >> value >> unit && unit == "kHz" && value > 0) return value / 1000.0;
	}
	return -1;
}
std::string gpuFrequency(const GpuDevice &gpu, const HwmonValues &hwmon) {
	double mhz = intelClock(gpu, false);
	if (gpu.vendor == "AMD") {
		mhz = number(hwmon.gfxClock) / 1e6;
		if (mhz <= 0) mhz = dpmClock(gpu.path / "pp_dpm_sclk", false);
		if (mhz <= 0) mhz = legacyClock(gpu, "current engine clock:");
	}
	return mhz > 0 ? gtop::fmt::mhz(mhz) : "";
}
std::string gpuMaxFrequency(const GpuDevice &gpu) {
	double mhz = intelClock(gpu, true);
	if (gpu.vendor == "AMD") mhz = dpmClock(gpu.path / "pp_dpm_sclk", true);
	return mhz > 0 ? gtop::fmt::mhz(mhz) : "";
}

std::string displayName(const GpuDevice &gpu) {
	const bool generic =
		gpu.name.find('[') != std::string::npos ||
		gpu.name.find("GPU (") != std::string::npos;
	if (!generic) return gpu.name;
	if (gpu.vendor == "NVIDIA") {
		for (const auto &device : discoverNvidiaGpus())
			if (pciBus(device.pci) == pciBus(gpu.pci) && !device.name.empty())
				return device.name;
	}
	if (gpu.vendor == "Intel" || gpu.vendor == "AMD") {
		for (const auto &device : discoverVulkanGpus())
			if (!gpu.vendorId.empty() &&
			    lower(device.vendorId) == lower(gpu.vendorId) &&
			    lower(device.deviceId) == lower(gpu.deviceId) && !device.name.empty())
				return device.name;
	}
	return gpu.name;
}

class LinuxProvider final : public gtop::GpuProvider {
public:
	gtop::Sample sample() override {
		refreshNvidiaData();
		const auto devices = discover();
		gtop::Sample sample;
		sample.platform = "Linux";
		if (devices.empty()) {
			sample.messages.push_back(
				gtop::i18n::tr(gtop::i18n::Text::MessageNoDrm));
			return sample;
		}
		const auto jetsonDevices = discoverJetsonGpus();
		bool jetsonAttached = false;
		for (const auto &gpu : devices) {
			gtop::GpuInfo info;
			info.name = clean(displayName(gpu));
			info.vendor = gpu.vendor;
			info.driver = gpu.driver;
			info.pci = gpu.pci;
			if (!gpu.pci.empty()) info.adapterId = "Linux:" + gpu.pci;
			info.technology = technologyFor(gpu);
			unsigned deviceId = 0;
			try { deviceId = static_cast<unsigned>(std::stoul(gpu.deviceId, nullptr, 16)); } catch (...) {}
			info.architecture = gtop::gpu::architecture(info.vendor, info.name, deviceId);
			if (info.vendor == "Intel" && gtop::gpu::hd3000(deviceId)) info.name = "Intel HD Graphics 3000";
			bool hasTemperature = false;

			if (!gpu.path.empty() && gpu.driver != "nvgpu") {
				std::string busy = read(gpu.path / "gpu_busy_percent");
				if (busy.empty()) busy = read(gpu.path / "gt_busy");
				const double busyValue = gtop::fmt::parsePercent(busy);
				if (busyValue >= 0)
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelGpu),
					     gtop::fmt::percent(busyValue), busyValue});

				const HwmonValues hwmon = hwmonValues(gpu.path);
				const std::string frequency = gpuFrequency(gpu, hwmon);
				if (!frequency.empty())
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelFrequency), frequency});
				const std::string maxFrequency = gpuMaxFrequency(gpu);
				if (!maxFrequency.empty())
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelMaxClock), maxFrequency});

				struct MemoryRow {
					bool dedicated;
					double used;
					double total;
				};
				std::vector<MemoryRow> memories;
				const auto addMemory = [&](const char *usedFile, const char *totalFile,
				                           bool dedicated) {
					const double used = number(read(gpu.path / usedFile)) / 1048576.0;
					const double total = number(read(gpu.path / totalFile)) / 1048576.0;
					if (used >= 0 && total > 0)
						memories.push_back({dedicated, used, total});
					else if (total > 0)
						info.metrics.push_back({gtop::i18n::tr(dedicated ? gtop::i18n::Text::LabelDedicated : gtop::i18n::Text::LabelSharedMax), gtop::fmt::mib(total)});
				};
				addMemory("mem_info_vram_used", "mem_info_vram_total", true);
				addMemory("mem_info_gtt_used", "mem_info_gtt_total", false);
				std::stable_sort(memories.begin(), memories.end(),
				                 [](const MemoryRow &left, const MemoryRow &right) {
					                 return left.used > right.used;
				                 });
				bool firstMemory = true;
				for (const auto &memory : memories) {
					info.metrics.push_back(
						{gtop::i18n::tr(memory.dedicated
						                    ? gtop::i18n::Text::LabelVram
						                    : gtop::i18n::Text::LabelShared),
						 gtop::fmt::ratio(memory.used, memory.total),
						 gtop::fmt::clampPercent(memory.used * 100.0 / memory.total),
						 !firstMemory});
					firstMemory = false;
				}

				if (gpu.vendor == "AMD") {
					double memClock = number(hwmon.memClock) / 1e6;
					if (memClock <= 0) memClock = dpmClock(gpu.path / "pp_dpm_mclk", false);
					if (memClock <= 0) memClock = legacyClock(gpu, "current memory clock:");
					if (memClock > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemClock), gtop::fmt::mhz(memClock)});
					const double maxMem = dpmClock(gpu.path / "pp_dpm_mclk", true);
					if (maxMem > 0) info.metrics.push_back({"Max mem clock", gtop::fmt::mhz(maxMem)});
					const double memBusy = number(read(gpu.path / "mem_busy_percent"));
					if (memBusy >= 0 && memBusy <= 100) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemBus), gtop::fmt::percent(memBusy), memBusy});
					const double hotspot = number(hwmon.hotspot) / 1000.0;
					const double memTemp = number(hwmon.memoryTemp) / 1000.0;
					if (hotspot > 0) info.metrics.push_back({"Hotspot", gtop::fmt::celsius(hotspot)});
					if (memTemp > 0) info.metrics.push_back({"Memory temp", gtop::fmt::celsius(memTemp)});
					const double voltage = number(hwmon.voltage) / 1000.0;
					if (voltage > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelVoltage), gtop::fmt::fixed(voltage, 3) + " V"});
				}
				const double temperature = number(hwmon.temperature) / 1000.0;
				if (temperature > 0) {
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
					     gtop::fmt::celsius(temperature)});
					hasTemperature = true;
				}
				const double power = averagePower(gpu, hwmon);
				if (power >= 0) {
					const double cap = number(hwmon.powerCap) / 1e6;
					if (cap > 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelPower),
							 gtop::fmt::fixed(power, 1) + "/" + gtop::fmt::fixed(cap, 1) +
								 " W",
							 gtop::fmt::clampPercent(power * 100.0 / cap)});
					else
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelPower),
							 gtop::fmt::watts(power)});
				}
				const double fan = number(hwmon.fan);
				const double pwm = number(hwmon.pwm), pwmMax = number(hwmon.pwmMax);
				if (gpu.vendor == "AMD" && pwm >= 0 && pwmMax > 0 && pwm <= pwmMax)
					info.metrics.push_back({"Fan duty", gtop::fmt::percent(pwm * 100 / pwmMax), pwm * 100 / pwmMax});
				if (fan >= 0)
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelFan),
						 gtop::fmt::fixed(fan, 0) + " RPM"});

			}

			if (gpu.vendor == "Intel") intelMetrics(gpu, info.metrics);
			if (gpu.vendor == "NVIDIA" && gpu.driver != "nvgpu")
				nvidiaMetrics(gpu, info.metrics);
			if (gpu.driver == "v3d")
				videoCoreTables(gpu, info.tables, info.metrics);
			if (gpu.vendor == "NVIDIA" && !jetsonAttached &&
			    !jetsonDevices.empty()) {
				jetsonMetrics(jetsonDevices.front(), info.metrics);
				jetsonAttached = true;
			}
			const bool tegraPanel =
				gpu.driver == "nvgpu" || (gpu.vendor == "NVIDIA" && jetsonAttached);
			if (!hasTemperature &&
			    (tegraPanel || gpu.driver == "v3d" || gpu.driver == "vc4" ||
			     gpu.driver == "vc4-drm")) {
				const double zone = thermalZone("gpu");
				if (zone > 0) {
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
					     gtop::fmt::celsius(zone)});
					hasTemperature = true;
				}
			}
			if (!hasTemperature &&
			    (gpu.driver == "v3d" || gpu.driver == "vc4" ||
			     gpu.driver == "vc4-drm")) {
				double soc = thermalZone("soc");
				if (soc <= 0)
					soc = number(read(sysRoot() / "class/thermal/thermal_zone0/temp")) /
					      1000.0;
				if (soc > 0)
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelSocTemp),
					     gtop::fmt::celsius(soc)});
			}

			auto collected = collect(gpu);
			Clients clients = std::move(collected.clients);
			const bool apiOnly =
				gpu.path.empty() && gpu.driver.find("Vulkan") != std::string::npos;
			if (apiOnly) {
				clients = collectApiProcesses();
				collected.engineBusy.clear();
			}
			appendEngineTable(info, collected.engineBusy);
			// DRM client engine deltas are not guaranteed full-device utilization.
			if (std::none_of(info.metrics.begin(), info.metrics.end(), [](const gtop::Metric &m) {
				return m.label == gtop::i18n::tr(gtop::i18n::Text::LabelGpu) && m.utilization >= 0;
			}) && !collected.engineBusy.empty()) {
				double peak = -1;
				for (const auto &entry : collected.engineBusy) peak = std::max(peak, entry.second);
				if (peak >= 0) info.metrics.push_back({"DRM client busy", gtop::fmt::percent(peak), peak});
			}
			if (!clients.empty() && !apiOnly)
				info.processSource = gtop::i18n::tr(gtop::i18n::Text::SourceDrmFdinfo);
			if (apiOnly)
				info.processSource = gtop::i18n::tr(gtop::i18n::Text::SourceApiOnly);
			else if (!clients.empty())
				info.processSource =
					gtop::i18n::tr(gtop::i18n::Text::SourceDrmEngineDelta);
			appendClientRows(info, clients);

			if (gpu.vendor == "NVIDIA") {
				for (const auto &process : nvidiaProcesses(gpu)) {
					gtop::ProcessRow row;
					row.pid = process.pid;
					row.name = clean(process.name);
					row.gpu = process.gpuPercent;
					row.usage = gtop::fmt::parsePercent(process.gpuPercent);
					std::string engines;
					auto addEngine = [&](const char *label, const std::string &value) {
						if (value.empty() || value == "N/A") return;
						if (!engines.empty()) engines += ",";
						engines += std::string(label) + " " + value;
					};
					addEngine("Enc", process.encoder);
					addEngine("Dec", process.decoder);
					row.memory = process.memoryMiB == "N/A"
					                 ? "N/A"
					                 : gtop::fmt::mib(number(process.memoryMiB));
					row.api = gtop::api::canonicalList(process.apis);
					row.engines = engines.empty() ? gtop::api::enginesForApi(row.api)
					                              : engines;
					info.processes.push_back(std::move(row));
				}
				std::stable_sort(info.processes.begin(), info.processes.end(),
				                 [](const gtop::ProcessRow &a, const gtop::ProcessRow &b) {
					                 return a.usage > b.usage;
				                 });
			}
			sample.gpus.push_back(std::move(info));
		}
		return sample;
	}
};

} // namespace

std::unique_ptr<gtop::GpuProvider> gtop::createPlatformProvider() {
	return std::make_unique<LinuxProvider>();
}
