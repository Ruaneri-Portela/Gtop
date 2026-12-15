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

#include <cstdint>
#include <string>
#include <vector>

namespace gtop::apple {

// Ralis de energia que o driver CLPC publica. Cada relatório é energia
// acumulada em nanojoules.
enum class ClpcRail { Cpu, Gpu, Ane, Dram, Dcs, Package };

struct ClpcReport {
	ClpcRail rail;
	uint64_t id;
	const char *name;
};

inline const char *clpcRailName(ClpcRail rail) {
	switch (rail) {
	case ClpcRail::Cpu: return "CPU Energy";
	case ClpcRail::Gpu: return "GPU Energy";
	case ClpcRail::Ane: return "ANE";
	case ClpcRail::Dram: return "DRAM";
	case ClpcRail::Dcs: return "DCS";
	case ClpcRail::Package: return "Package Energy";
	}
	return "";
}

// Relatórios de energia CLPC conhecidos para `bundle` no macOS `osMajor`.
//
// A tabela de chaves e os índices do macOS 27 vêm do macpow (MIT, Copyright
// (c) 2026 Anton Bukov), cujas chaves foram extraídas do macmon. Os IDs são
// opacos: (índice da tabela << 32) | chave. Um driver ou versão desconhecida
// devolve vazio em vez de arriscar ler um contador sem relação.
inline std::vector<ClpcReport> clpcEnergyReports(const std::string &bundle,
                                                int osMajor) {
	if (osMajor != 27) return {};

	struct Keys {
		const char *bundle;
		uint32_t cpu;
		uint32_t gpu;
		uint32_t ane;
		uint32_t ram;
		uint32_t dcs;
		uint32_t chip;
	};
	// clang-format off
	static const Keys table[] = {
	    {"com.apple.driver.AppleT8103CLPCv3", 0x2cdd31f2, 0x21becf42, 0x0667fb81, 0xc0c20839, 0x31d3e1e7, 0xd6858d06},
	    {"com.apple.driver.AppleT6000CLPCv3", 0x47479059, 0x4519bf1e, 0x9aaa17f8, 0xd6ca0cfb, 0x05cac729, 0x3c7af4b5},
	    {"com.apple.driver.AppleT6002CLPC",   0xb501816b, 0x9e2c3e8b, 0x14d5a574, 0x76704b08, 0x2d7b7fb2, 0xe16c1380},
	    {"com.apple.driver.AppleT8112CLPC",   0xb5435137, 0x638d9d52, 0xea089c36, 0x8b6e0faa, 0x9a6e145a, 0x824bcad4},
	    {"com.apple.driver.AppleT6020CLPC",   0xe301cd75, 0x8f34cc7a, 0x7415fb0f, 0x26244bb6, 0x5f31a20f, 0x9877104c},
	    {"com.apple.driver.AppleT6022CLPC",   0x76f5fd21, 0x90624499, 0x3c097307, 0xe8f2ddf9, 0xfa865a91, 0xef56ddf3},
	    {"com.apple.driver.AppleT8122CLPC",   0x54b51c99, 0xce2dd9dc, 0x960afe2f, 0x0b9641d3, 0x0d802b66, 0x9709cb31},
	    {"com.apple.driver.AppleT6030CLPC",   0xbe03a01a, 0x472d6c9c, 0xb8990c38, 0x23809c0f, 0xb5944c6a, 0xd9ac8450},
	    {"com.apple.driver.AppleT6031CLPC",   0xd81e0084, 0x1085f98b, 0x313a3be1, 0x65ff699d, 0x10cb1f6a, 0xfc3fce99},
	    {"com.apple.driver.AppleT6032CLPC",   0xf4a21308, 0x85e80513, 0x63dc8e25, 0x63dcaae5, 0x8cc13c13, 0xfaa8ecc3},
	    {"com.apple.driver.AppleT8132CLPC",   0x4a854d94, 0x3b3e3b79, 0x1ff4a9ec, 0x9a44d225, 0xe34048d2, 0x6ab990d0},
	    {"com.apple.driver.AppleT6041CLPC",   0x263cf1f0, 0x22e4cf59, 0x7849fb5c, 0xfe932624, 0x8fc8575c, 0xf70848a3},
	    {"com.apple.driver.AppleT8140CLPC",   0x9bf54436, 0xef70589c, 0x569d941b, 0x035f5005, 0x53442391, 0x7f14616c},
	    {"com.apple.driver.AppleT8142CLPC",   0x43708744, 0x6a010933, 0xbc5efdf0, 0xe13633aa, 0x2b8d7fec, 0xa65ab9a8},
	    {"com.apple.driver.AppleT6050CLPC",   0xd3ab60bb, 0x27cd4ce5, 0x8c0f1c59, 0xf3c81737, 0x3d89affa, 0x958cfda5},
	    {"com.apple.driver.AppleT6050dCLPC",  0x18b3010e, 0xedeca11a, 0x188bd883, 0xa33196f9, 0x0b3c717e, 0x9ee79a95},
	    {"com.apple.driver.AppleT8152CLPC",   0x485d4bfc, 0x11784654, 0x9380c6bb, 0xe17c13bf, 0x4e80dc41, 0xf6ed063b},
	};
	// clang-format on

	const Keys *found = nullptr;
	for (const auto &entry : table) {
		if (bundle == entry.bundle) {
			found = &entry;
			break;
		}
	}
	if (!found) return {};

	constexpr uint32_t cpuIndex = 16;
	constexpr uint32_t clustersIndex = 17;
	constexpr uint32_t aneIndex = 24;
	constexpr uint32_t gpuIndex = 25;
	constexpr uint32_t ramIndex = 26;
	constexpr uint32_t dcsIndex = 27;
	constexpr uint32_t chipIndex = 9;
	(void)clustersIndex;

	const auto id = [](uint32_t index, uint32_t key) {
		return (static_cast<uint64_t>(index) << 32) | key;
	};

	return {
	    {ClpcRail::Cpu, id(cpuIndex, found->cpu), clpcRailName(ClpcRail::Cpu)},
	    {ClpcRail::Gpu, id(gpuIndex, found->gpu), clpcRailName(ClpcRail::Gpu)},
	    {ClpcRail::Ane, id(aneIndex, found->ane), clpcRailName(ClpcRail::Ane)},
	    {ClpcRail::Dram, id(ramIndex, found->ram), clpcRailName(ClpcRail::Dram)},
	    {ClpcRail::Dcs, id(dcsIndex, found->dcs), clpcRailName(ClpcRail::Dcs)},
	    {ClpcRail::Package, id(chipIndex, found->chip), clpcRailName(ClpcRail::Package)},
	};
}

} // namespace gtop::apple
