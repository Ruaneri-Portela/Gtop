#include "levelzero.hpp"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace gtop::win {
namespace {

// Tipos mínimos do ABI do Sysman; layouts conferidos com zes_api.h 1.22.
struct FrequencyState {
	uint32_t stype;
	const void *pNext;
	double currentVoltage;
	double request;
	double tdp;
	double efficient;
	double actual;
	uint32_t throttleReasons;
};
static_assert(sizeof(FrequencyState) == 64, "zes_freq_state_t layout");

// Layout from Level Zero zes_api.h (ze_bool_t is uint8_t).
struct FrequencyProperties {
	uint32_t stype;
	void *pNext;
	uint32_t type;
	uint8_t onSubdevice;
	uint32_t subdeviceId;
	uint8_t canControl, isThrottleEventSupported;
	double min, max;
};
struct TemperatureProperties {
	uint32_t stype;
	void *pNext;
	uint32_t type;
	uint8_t onSubdevice;
	uint32_t subdeviceId;
	double maxTemperature;
	uint8_t isCriticalTempSupported, isThreshold1Supported, isThreshold2Supported;
};
static_assert(sizeof(FrequencyProperties) == 48 && sizeof(TemperatureProperties) == 48,
              "Sysman properties ABI (64-bit)");

struct PowerEnergyCounter {
	uint64_t energy;
	uint64_t timestamp;
};
static_assert(sizeof(PowerEnergyCounter) == 16,
              "zes_power_energy_counter_t layout");

constexpr uint32_t kFrequencyStateType = 0x1b;

using InitFn = int (*)(uint32_t);
using DriverGetFn = int (*)(uint32_t *, void **);
using DeviceGetFn = int (*)(void *, uint32_t *, void **);
using EnumFn = int (*)(void *, uint32_t *, void **);
using FrequencyStateFn = int (*)(void *, FrequencyState *);
using FrequencyPropertiesFn = int (*)(void *, FrequencyProperties *);
using TemperaturePropertiesFn = int (*)(void *, TemperatureProperties *);
using PowerEnergyFn = int (*)(void *, PowerEnergyCounter *);
using TemperatureStateFn = int (*)(void *, double *);

struct Api {
	HMODULE library = nullptr;
	bool initialized = false;
	InitFn init = nullptr;
	DriverGetFn driverGet = nullptr;
	DeviceGetFn deviceGet = nullptr;
	EnumFn enumFrequency = nullptr;
	FrequencyStateFn frequencyState = nullptr;
	FrequencyPropertiesFn frequencyProperties = nullptr;
	TemperaturePropertiesFn temperatureProperties = nullptr;
	EnumFn enumPower = nullptr;
	PowerEnergyFn powerEnergy = nullptr;
	EnumFn enumTemperature = nullptr;
	TemperatureStateFn temperatureState = nullptr;
};

template <typename Function>
Function resolve(HMODULE library, const char *name) {
	return reinterpret_cast<Function>(
		reinterpret_cast<void *>(GetProcAddress(library, name)));
}

const Api &api() {
	static const Api instance = [] {
		Api result;
		result.library = LoadLibraryW(L"ze_loader.dll");
		if (!result.library) return result;
		result.init = resolve<InitFn>(result.library, "zesInit");
		result.driverGet = resolve<DriverGetFn>(result.library, "zesDriverGet");
		result.deviceGet = resolve<DeviceGetFn>(result.library, "zesDeviceGet");
		result.enumFrequency =
			resolve<EnumFn>(result.library, "zesDeviceEnumFrequencyDomains");
		result.frequencyState =
			resolve<FrequencyStateFn>(result.library, "zesFrequencyGetState");
		result.frequencyProperties = resolve<FrequencyPropertiesFn>(result.library, "zesFrequencyGetProperties");
		result.temperatureProperties = resolve<TemperaturePropertiesFn>(result.library, "zesTemperatureGetProperties");
		result.enumPower =
			resolve<EnumFn>(result.library, "zesDeviceEnumPowerDomains");
		result.powerEnergy =
			resolve<PowerEnergyFn>(result.library, "zesPowerGetEnergyCounter");
		result.enumTemperature =
			resolve<EnumFn>(result.library, "zesDeviceEnumTemperatureSensors");
		result.temperatureState = resolve<TemperatureStateFn>(
			result.library, "zesTemperatureGetState");
		if (!result.init || !result.driverGet || !result.deviceGet) {
			FreeLibrary(result.library);
			return Api{};
		}
		if (result.init(0) != 0) {
			// Pode já ter sido inicializado por outro componente do processo.
			uint32_t drivers = 0;
			if (result.driverGet(&drivers, nullptr) != 0) {
				FreeLibrary(result.library);
				return Api{};
			}
		}
		result.initialized = true;
		return result;
	}();
	return instance;
}

template <typename Function>
std::vector<void *> enumerate(Function function, void *device) {
	std::vector<void *> handles;
	if (!function) return handles;
	uint32_t count = 0;
	if (function(device, &count, nullptr) != 0 || count == 0) return handles;
	handles.assign(count, nullptr);
	if (function(device, &count, handles.data()) != 0) return {};
	handles.resize(count);
	return handles;
}

} // namespace

struct LevelZeroQuery::Impl {
	struct Handles {
		std::vector<void *> frequency;
		std::vector<void *> power;
		std::vector<void *> temperature;
	};
	std::vector<void *> devices;
	std::vector<Handles> handles;
	std::map<void *, std::pair<uint64_t, uint64_t>> previousEnergy;
};

LevelZeroQuery::LevelZeroQuery() : impl_(std::make_unique<Impl>()) {
	const Api &levelZero = api();
	if (!levelZero.initialized) return;

	uint32_t driverCount = 0;
	if (levelZero.driverGet(&driverCount, nullptr) != 0 || driverCount == 0) return;
	std::vector<void *> drivers(driverCount, nullptr);
	if (levelZero.driverGet(&driverCount, drivers.data()) != 0) return;
	drivers.resize(driverCount);
	if (drivers.empty() || !drivers.front()) return;

	uint32_t deviceCount = 0;
	if (levelZero.deviceGet(drivers.front(), &deviceCount, nullptr) != 0 ||
	    deviceCount == 0)
		return;
	impl_->devices.assign(deviceCount, nullptr);
	if (levelZero.deviceGet(drivers.front(), &deviceCount, impl_->devices.data()) != 0) {
		impl_->devices.clear();
		return;
	}
	impl_->devices.resize(deviceCount);
	impl_->handles.resize(deviceCount);
	for (size_t i = 0; i < impl_->devices.size(); ++i) {
		void *device = impl_->devices[i];
		if (!device) continue;
		impl_->handles[i].frequency = enumerate(levelZero.enumFrequency, device);
		impl_->handles[i].power = enumerate(levelZero.enumPower, device);
		impl_->handles[i].temperature = enumerate(levelZero.enumTemperature, device);
	}
}

LevelZeroQuery::~LevelZeroQuery() = default;

std::vector<LevelZeroReading> LevelZeroQuery::read() {
	std::vector<LevelZeroReading> result(impl_->devices.size());
	const Api &levelZero = api();
	if (!levelZero.initialized) return result;

	for (size_t i = 0; i < result.size() && i < impl_->handles.size(); ++i) {
		auto &reading = result[i];
		const auto &handles = impl_->handles[i];
		for (void *handle : handles.frequency) {
			FrequencyState state{};
			state.stype = kFrequencyStateType;
			if (!levelZero.frequencyState ||
			    levelZero.frequencyState(handle, &state) != 0)
				continue;
			FrequencyProperties props{}; props.stype = 0x9;
			if (!levelZero.frequencyProperties || levelZero.frequencyProperties(handle, &props) != 0) continue;
			if (props.type == 0) {
				if (std::isfinite(state.actual) && state.actual > 0) reading.clockMHz = std::max(reading.clockMHz, state.actual);
				if (std::isfinite(props.max) && props.max > 0) reading.maxClockMHz = std::max(reading.maxClockMHz, props.max);
				if (std::isfinite(state.currentVoltage) && state.currentVoltage > 0) reading.voltageV = std::max(reading.voltageV, state.currentVoltage);
			} else if (props.type == 1) {
				if (std::isfinite(state.actual) && state.actual > 0) reading.memoryClockMHz = std::max(reading.memoryClockMHz, state.actual);
				if (std::isfinite(props.max) && props.max > 0) reading.maxMemoryClockMHz = std::max(reading.maxMemoryClockMHz, props.max);
			}
		}
		for (void *handle : handles.temperature) {
			double value = 0;
			if (!levelZero.temperatureState ||
			    levelZero.temperatureState(handle, &value) != 0)
				continue;
			TemperatureProperties props{}; props.stype = 0x14;
			if (!std::isfinite(value) || value <= 0 || value > 150 ||
			    !levelZero.temperatureProperties || levelZero.temperatureProperties(handle, &props) != 0) continue;
			if (props.type == 1) reading.temperatureC = std::max(reading.temperatureC, value);
			else if (props.type == 2) reading.memoryTemperatureC = std::max(reading.memoryTemperatureC, value);
		}
		for (void *handle : handles.power) {
			PowerEnergyCounter counter{};
			if (!levelZero.powerEnergy || levelZero.powerEnergy(handle, &counter) != 0)
				continue;
			const auto previous = impl_->previousEnergy.find(handle);
			if (previous != impl_->previousEnergy.end() &&
			    counter.timestamp > previous->second.second &&
			    counter.energy >= previous->second.first) {
				const double watts =
					static_cast<double>(counter.energy - previous->second.first) /
					static_cast<double>(counter.timestamp - previous->second.second);
				reading.powerW = std::max(reading.powerW, watts);
			}
			impl_->previousEnergy[handle] = {counter.energy, counter.timestamp};
		}
	}
	return result;
}

} // namespace gtop::win
