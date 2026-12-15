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
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// Sensores térmicos do AppleSMC agrupados pelo prefixo da chave, a mesma
// convenção do macpow: Tg* = GPU, Ta* = ANE, Tp*/Te* = CPU.
struct SmcTemperatures {
	std::optional<double> gpu;
	std::optional<double> ane;
	std::optional<double> cpu;
	std::optional<double> soc;
	std::size_t sensors = 0;
};

// Acesso ao AppleSMC (somente leitura) para temperatura e ventoinhas.
// Protocolo adaptado do btop (Apache-2.0) e do macpow (MIT).
class SmcConnection {
  public:
	SmcConnection();
	~SmcConnection();
	SmcConnection(const SmcConnection &) = delete;
	SmcConnection &operator=(const SmcConnection &) = delete;

	bool available() const { return connection_ != 0; }

	SmcTemperatures temperatures();
	std::vector<double> fanRpm();

  private:
	struct KeyInfo {
		uint32_t dataSize = 0;
		uint32_t dataType = 0;
		uint8_t dataAttributes = 0;
	};
	struct TempKey {
		uint32_t key = 0;
		KeyInfo info;
		enum class Category { Gpu, Ane, Cpu, Other } category = Category::Other;
	};

	bool discoverTemperatureKeys();
	bool readKeyInfo(uint32_t key, KeyInfo &info) const;
	bool readKeyBytes(uint32_t key, const KeyInfo &info, uint8_t *bytes) const;
	std::optional<double> readTemperature(const TempKey &sensor) const;

	uint32_t connection_ = 0;
	bool keysDiscovered_ = false;
	bool keysAttempted_ = false;
	std::vector<TempKey> temperatureKeys_;
	uint32_t fanCount_ = 0;
};
