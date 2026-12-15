#include "nvml.hpp"

#define NOMINMAX
#include <windows.h>

namespace gtop::win {
namespace {

constexpr int kNvmlSuccess = 0;
constexpr int kTemperatureGpu = 0;
constexpr int kClockGraphics = 0;
constexpr int kClockMemory = 2;

struct Utilization {
	unsigned int gpu;
	unsigned int memory;
};

struct MemoryInfo {
	unsigned long long total;
	unsigned long long free;
	unsigned long long used;
};

using InitFn = int (*)();
using ShutdownFn = int (*)();
using CountFn = int (*)(unsigned int *);
using HandleFn = int (*)(unsigned int, void **);
using NameFn = int (*)(void *, char *, unsigned int);
using TemperatureFn = int (*)(void *, int, unsigned int *);
using PowerFn = int (*)(void *, unsigned int *);
using ClockFn = int (*)(void *, int, unsigned int *);
using UtilizationFn = int (*)(void *, Utilization *);
using MediaFn = int (*)(void *, unsigned int *, unsigned int *);
using MemoryFn = int (*)(void *, MemoryInfo *);
using FanFn = int (*)(void *, unsigned int *);
using PcieFn = int (*)(void *, unsigned int *);

struct Api {
	HMODULE library = nullptr;
	bool initialized = false;
	InitFn init = nullptr;
	ShutdownFn shutdown = nullptr;
	CountFn count = nullptr;
	HandleFn handle = nullptr;
	NameFn name = nullptr;
	TemperatureFn temperature = nullptr;
	PowerFn power = nullptr;
	PowerFn powerLimit = nullptr;
	ClockFn clock = nullptr;
	ClockFn maxClock = nullptr;
	UtilizationFn utilization = nullptr;
	MediaFn encoder = nullptr;
	MediaFn decoder = nullptr;
	MemoryFn memory = nullptr;
	FanFn fan = nullptr;
	PcieFn pcieGeneration = nullptr;
	PcieFn pcieWidth = nullptr;
};

template <typename Function>
Function resolve(HMODULE library, const char *name) {
	return reinterpret_cast<Function>(
		reinterpret_cast<void *>(GetProcAddress(library, name)));
}

const Api &api() {
	static const Api instance = [] {
		Api result;
		result.library = LoadLibraryW(L"nvml.dll");
		if (!result.library) return result;
		result.init = resolve<InitFn>(result.library, "nvmlInit_v2");
		if (!result.init) result.init = resolve<InitFn>(result.library, "nvmlInit");
		result.shutdown = resolve<ShutdownFn>(result.library, "nvmlShutdown");
		result.count = resolve<CountFn>(result.library, "nvmlDeviceGetCount_v2");
		if (!result.count)
			result.count = resolve<CountFn>(result.library, "nvmlDeviceGetCount");
		result.handle =
			resolve<HandleFn>(result.library, "nvmlDeviceGetHandleByIndex_v2");
		if (!result.handle)
			result.handle =
				resolve<HandleFn>(result.library, "nvmlDeviceGetHandleByIndex");
		result.name = resolve<NameFn>(result.library, "nvmlDeviceGetName");
		result.temperature =
			resolve<TemperatureFn>(result.library, "nvmlDeviceGetTemperature");
		result.power = resolve<PowerFn>(result.library, "nvmlDeviceGetPowerUsage");
		result.powerLimit =
			resolve<PowerFn>(result.library, "nvmlDeviceGetEnforcedPowerLimit");
		result.clock = resolve<ClockFn>(result.library, "nvmlDeviceGetClockInfo");
		result.maxClock = resolve<ClockFn>(result.library, "nvmlDeviceGetMaxClockInfo");
		result.utilization = resolve<UtilizationFn>(
			result.library, "nvmlDeviceGetUtilizationRates");
		result.encoder = resolve<MediaFn>(
			result.library, "nvmlDeviceGetEncoderUtilization");
		result.decoder = resolve<MediaFn>(
			result.library, "nvmlDeviceGetDecoderUtilization");
		result.memory = resolve<MemoryFn>(result.library, "nvmlDeviceGetMemoryInfo");
		result.fan = resolve<FanFn>(result.library, "nvmlDeviceGetFanSpeed");
		result.pcieGeneration = resolve<PcieFn>(
			result.library, "nvmlDeviceGetCurrPcieLinkGeneration");
		result.pcieWidth = resolve<PcieFn>(
			result.library, "nvmlDeviceGetCurrPcieLinkWidth");
		if (!result.init || !result.count || !result.handle) {
			FreeLibrary(result.library);
			return Api{};
		}
		if (result.init() != kNvmlSuccess) {
			FreeLibrary(result.library);
			return Api{};
		}
		result.initialized = true;
		return result;
	}();
	return instance;
}

double mib(unsigned long long bytes) {
	return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

} // namespace

std::vector<NvmlDevice> queryNvml() {
	std::vector<NvmlDevice> devices;
	const Api &nvml = api();
	if (!nvml.initialized) return devices;
	unsigned int deviceCount = 0;
	if (nvml.count(&deviceCount) != kNvmlSuccess) return devices;
	for (unsigned int index = 0; index < deviceCount; ++index) {
		void *device = nullptr;
		if (nvml.handle(index, &device) != kNvmlSuccess || !device) continue;
		NvmlDevice result;
		char name[96]{};
		if (nvml.name && nvml.name(device, name, sizeof(name)) == kNvmlSuccess)
			result.name = name;
		unsigned int value = 0;
		if (nvml.temperature &&
		    nvml.temperature(device, kTemperatureGpu, &value) == kNvmlSuccess)
			result.temperatureC = value;
		if (nvml.power && nvml.power(device, &value) == kNvmlSuccess)
			result.powerW = value / 1000.0;
		if (nvml.powerLimit && nvml.powerLimit(device, &value) == kNvmlSuccess)
			result.powerLimitW = value / 1000.0;
		if (nvml.clock && nvml.clock(device, kClockGraphics, &value) == kNvmlSuccess)
			result.graphicsClockMHz = value;
		if (nvml.clock && nvml.clock(device, kClockMemory, &value) == kNvmlSuccess)
			result.memoryClockMHz = value;
		if (nvml.maxClock && nvml.maxClock(device, kClockGraphics, &value) == kNvmlSuccess)
			result.maxGraphicsClockMHz = value;
		if (nvml.maxClock && nvml.maxClock(device, kClockMemory, &value) == kNvmlSuccess)
			result.maxMemoryClockMHz = value;
		Utilization utilization{};
		if (nvml.utilization &&
		    nvml.utilization(device, &utilization) == kNvmlSuccess) {
			result.gpuUtilization = utilization.gpu;
			result.memoryUtilization = utilization.memory;
		}
		unsigned int sampling = 0;
		if (nvml.encoder &&
		    nvml.encoder(device, &value, &sampling) == kNvmlSuccess)
			result.encoderUtilization = value;
		if (nvml.decoder &&
		    nvml.decoder(device, &value, &sampling) == kNvmlSuccess)
			result.decoderUtilization = value;
		MemoryInfo memory{};
		if (nvml.memory && nvml.memory(device, &memory) == kNvmlSuccess) {
			result.memoryTotalMiB = mib(memory.total);
			result.memoryUsedMiB = mib(memory.used);
		}
		if (nvml.fan && nvml.fan(device, &value) == kNvmlSuccess)
			result.fanPercent = value;
		if (nvml.pcieGeneration &&
		    nvml.pcieGeneration(device, &result.pcieGeneration) != kNvmlSuccess)
			result.pcieGeneration = 0;
		if (nvml.pcieWidth &&
		    nvml.pcieWidth(device, &result.pcieWidth) != kNvmlSuccess)
			result.pcieWidth = 0;
		devices.push_back(std::move(result));
	}
	return devices;
}

} // namespace gtop::win
