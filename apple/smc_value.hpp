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
#include <cstring>
#include <optional>

namespace gtop::apple {

// FourCC de um tipo/chave do SMC ("flt ", "sp78", ...).
inline constexpr uint32_t smcType(const char *text) {
	return static_cast<uint32_t>(static_cast<uint8_t>(text[0])) << 24 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[1])) << 16 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[2])) << 8 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[3]));
}

// Decodifica os tipos numéricos usados pelos sensores e ventoinhas do SMC.
// Payload curto para o tipo ou tipo desconhecido devolve nullopt: ler os bytes
// como float produziria um número com cara de medida sem ser um.
inline std::optional<double> decodeSmcNumeric(uint32_t type, const uint8_t *bytes,
                                              uint32_t size) {
	if (type == smcType("flt ") && size >= 4) {
		float value = 0;
		std::memcpy(&value, bytes, sizeof(value));
		return value;
	}
	if (type == smcType("ioft") && size >= 8) {
		uint64_t raw = 0;
		std::memcpy(&raw, bytes, sizeof(raw));
		return static_cast<double>(raw) / 65536.0;
	}
	if (type == smcType("sp78") && size >= 2) {
		const auto raw = static_cast<int16_t>((bytes[0] << 8) | bytes[1]);
		return static_cast<double>(raw) / 256.0;
	}
	if (type == smcType("fpe2") && size >= 2) {
		const auto raw = static_cast<uint16_t>((bytes[0] << 8) | bytes[1]);
		return static_cast<double>(raw) / 4.0;
	}
	return std::nullopt;
}

} // namespace gtop::apple
