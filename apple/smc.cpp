/* Copyright 2026 Ruaneri Portela (ruaneriportela@outlook.com)

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

           http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/
#include "smc.hpp"
#include "smc_value.hpp"

#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <string>

namespace {

constexpr uint32_t kKernelIndexSmc = 2;
constexpr uint8_t kCmdReadBytes = 5;
constexpr uint8_t kCmdReadIndex = 8;
constexpr uint8_t kCmdReadKeyInfo = 9;

struct SmcVers {
	uint8_t major;
	uint8_t minor;
	uint8_t build;
	uint8_t reserved;
	uint16_t release;
};

struct SmcPLimitData {
	uint16_t version;
	uint16_t length;
	uint32_t cpuPLimit;
	uint32_t gpuPLimit;
	uint32_t memPLimit;
};

struct SmcKeyInfo {
	uint32_t dataSize;
	uint32_t dataType;
	uint8_t dataAttributes;
};

struct SmcKeyData {
	uint32_t key;
	SmcVers vers;
	SmcPLimitData pLimitData;
	SmcKeyInfo keyInfo;
	uint8_t result;
	uint8_t status;
	uint8_t data8;
	uint32_t data32;
	uint8_t bytes[32];
};

uint32_t fourcc(const char *text) {
	return static_cast<uint32_t>(static_cast<uint8_t>(text[0])) << 24 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[1])) << 16 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[2])) << 8 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[3]));
}

std::string fourccString(uint32_t value) {
	std::string text(4, ' ');
	text[0] = static_cast<char>(value >> 24);
	text[1] = static_cast<char>(value >> 16);
	text[2] = static_cast<char>(value >> 8);
	text[3] = static_cast<char>(value);
	return text;
}

std::optional<double> decodeNumeric(uint32_t type, const uint8_t *bytes,
                                    uint32_t size) {
	return gtop::apple::decodeSmcNumeric(type, bytes, size);
}

// Média dos sensores plausíveis. Um SoC ligado não fica abaixo de 10 °C nem
// acima de 125 °C; valores fora disso são leituras inválidas de sensores que
// não existem neste modelo.
std::optional<double> averagePlausible(const std::vector<double> &values) {
	std::vector<double> valid;
	for (double value : values) {
		if (value >= 10.0 && value <= 125.0) valid.push_back(value);
	}
	if (valid.empty()) return std::nullopt;
	return std::accumulate(valid.begin(), valid.end(), 0.0) /
	       static_cast<double>(valid.size());
}

} // namespace

SmcConnection::SmcConnection() {
	io_service_t service =
	    IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("AppleSMC"));
	if (service == 0) return;
	io_connect_t connection = 0;
	const kern_return_t result = IOServiceOpen(service, mach_task_self(), 0, &connection);
	IOObjectRelease(service);
	if (result == KERN_SUCCESS) connection_ = connection;
}

SmcConnection::~SmcConnection() {
	if (connection_ != 0) IOServiceClose(connection_);
}

bool SmcConnection::readKeyInfo(uint32_t key, KeyInfo &info) const {
	if (connection_ == 0) return false;
	SmcKeyData input{};
	SmcKeyData output{};
	input.key = key;
	input.data8 = kCmdReadKeyInfo;
	size_t outputSize = sizeof(output);
	if (IOConnectCallStructMethod(connection_, kKernelIndexSmc, &input, sizeof(input),
	                              &output, &outputSize) != KERN_SUCCESS)
		return false;
	info.dataSize = output.keyInfo.dataSize;
	info.dataType = output.keyInfo.dataType;
	info.dataAttributes = output.keyInfo.dataAttributes;
	return true;
}

bool SmcConnection::readKeyBytes(uint32_t key, const KeyInfo &info,
                                 uint8_t *bytes) const {
	if (connection_ == 0) return false;
	SmcKeyData input{};
	SmcKeyData output{};
	input.key = key;
	input.data8 = kCmdReadBytes;
	input.keyInfo.dataSize = info.dataSize;
	input.keyInfo.dataType = info.dataType;
	input.keyInfo.dataAttributes = info.dataAttributes;
	size_t outputSize = sizeof(output);
	if (IOConnectCallStructMethod(connection_, kKernelIndexSmc, &input, sizeof(input),
	                              &output, &outputSize) != KERN_SUCCESS)
		return false;
	std::memcpy(bytes, output.bytes, sizeof(output.bytes));
	return true;
}

bool SmcConnection::discoverTemperatureKeys() {
	if (keysAttempted_) return keysDiscovered_;
	keysAttempted_ = true;
	if (connection_ == 0) return false;

	KeyInfo countInfo{};
	if (!readKeyInfo(fourcc("#KEY"), countInfo) || countInfo.dataSize == 0) return false;
	uint8_t countBytes[32]{};
	if (!readKeyBytes(fourcc("#KEY"), countInfo, countBytes)) return false;
	const uint32_t count = static_cast<uint32_t>(countBytes[0]) << 24 |
	                       static_cast<uint32_t>(countBytes[1]) << 16 |
	                       static_cast<uint32_t>(countBytes[2]) << 8 | countBytes[3];
	const uint32_t bounded = std::min(count, 32768u);

	for (uint32_t index = 0; index < bounded; ++index) {
		SmcKeyData input{};
		SmcKeyData output{};
		input.data8 = kCmdReadIndex;
		input.data32 = index;
		size_t outputSize = sizeof(output);
		if (IOConnectCallStructMethod(connection_, kKernelIndexSmc, &input,
		                              sizeof(input), &output, &outputSize) != KERN_SUCCESS)
			continue;
		if (output.key == 0) continue;
		const std::string name = fourccString(output.key);
		if (name.empty() || name[0] != 'T') continue;
		KeyInfo info{};
		if (!readKeyInfo(output.key, info) || info.dataSize == 0) continue;
		if (info.dataType != fourcc("flt ") && info.dataType != fourcc("ioft") &&
		    info.dataType != fourcc("sp78"))
			continue;
		TempKey sensor;
		sensor.key = output.key;
		sensor.info = info;
		if (name.rfind("Tg", 0) == 0)
			sensor.category = TempKey::Category::Gpu;
		else if (name.rfind("Ta", 0) == 0)
			sensor.category = TempKey::Category::Ane;
		else if (name.rfind("Tp", 0) == 0 || name.rfind("Te", 0) == 0)
			sensor.category = TempKey::Category::Cpu;
		temperatureKeys_.push_back(sensor);
	}
	keysDiscovered_ = !temperatureKeys_.empty();
	return keysDiscovered_;
}

std::optional<double> SmcConnection::readTemperature(const TempKey &sensor) const {
	uint8_t bytes[32]{};
	if (!readKeyBytes(sensor.key, sensor.info, bytes)) return std::nullopt;
	return decodeNumeric(sensor.info.dataType, bytes, sensor.info.dataSize);
}

SmcTemperatures SmcConnection::temperatures() {
	SmcTemperatures result;
	if (!discoverTemperatureKeys()) return result;
	std::vector<double> gpu;
	std::vector<double> ane;
	std::vector<double> cpu;
	std::vector<double> all;
	for (const auto &sensor : temperatureKeys_) {
		const auto value = readTemperature(sensor);
		if (!value) continue;
		all.push_back(*value);
		++result.sensors;
		switch (sensor.category) {
		case TempKey::Category::Gpu: gpu.push_back(*value); break;
		case TempKey::Category::Ane: ane.push_back(*value); break;
		case TempKey::Category::Cpu: cpu.push_back(*value); break;
		case TempKey::Category::Other: break;
		}
	}
	result.gpu = averagePlausible(gpu);
	result.ane = averagePlausible(ane);
	result.cpu = averagePlausible(cpu);
	result.soc = averagePlausible(all);
	return result;
}

std::vector<double> SmcConnection::fanRpm() {
	std::vector<double> result;
	if (connection_ == 0) return result;
	KeyInfo info{};
	if (!readKeyInfo(fourcc("FNum"), info) || info.dataSize == 0) return result;
	uint8_t countBytes[32]{};
	if (!readKeyBytes(fourcc("FNum"), info, countBytes)) return result;
	const uint32_t fans = countBytes[0];
	for (uint32_t index = 0; index < std::min(fans, 8u); ++index) {
		char key[5] = {'F', static_cast<char>('0' + index), 'A', 'c', '\0'};
		KeyInfo fanInfo{};
		if (!readKeyInfo(fourcc(key), fanInfo) || fanInfo.dataSize == 0) continue;
		uint8_t bytes[32]{};
		if (!readKeyBytes(fourcc(key), fanInfo, bytes)) continue;
		const auto rpm = decodeNumeric(fanInfo.dataType, bytes, fanInfo.dataSize);
		if (rpm && *rpm >= 0.0 && *rpm <= 20000.0) result.push_back(*rpm);
	}
	return result;
}
