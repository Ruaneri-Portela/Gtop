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

#include <CoreFoundation/CoreFoundation.h>

#include <chrono>
#include <optional>
#include <vector>

#include "clpc_keys.hpp"

// Energia por rali lida do driver CLPC. No macOS 27 o "Energy Model" do PMGR
// só é recalculado para quem tem a entitlement privada
// com.apple.private.pmgr.nrg.reporting; o CLPC publica os mesmos acumuladores
// sem esse bloqueio. Portado do macpow (MIT).
struct ClpcRails {
	bool available = false;
	std::optional<double> cpu;
	std::optional<double> gpu;
	std::optional<double> ane;
	std::optional<double> dram;
	std::optional<double> dcs;
	std::optional<double> package;
};

class ClpcSampler {
  public:
	struct Wanted {
		uint64_t driver = 0;
		gtop::apple::ClpcReport report{};
	};

	ClpcSampler();
	~ClpcSampler();
	ClpcSampler(const ClpcSampler &) = delete;
	ClpcSampler &operator=(const ClpcSampler &) = delete;

	// Watts desde a chamada anterior (a primeira cobre o tempo desde a
	// construção do objeto).
	ClpcRails sample();

  private:
	using Clock = std::chrono::steady_clock;

	bool subscribe(const std::vector<Wanted> &wanted);
	void reset();

	CFTypeRef subscription_ = nullptr;
	CFMutableDictionaryRef channels_ = nullptr;
	CFDictionaryRef previous_ = nullptr;
	Clock::time_point timestamp_{};
	std::vector<Wanted> delivered_;
};
