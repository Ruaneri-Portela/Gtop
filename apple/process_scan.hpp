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

#include <sys/_types/_pid_t.h>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <unordered_set>

// Processo que carregou uma API de GPU (OpenCL, Metal, Vulkan...) mesmo sem
// aparecer como cliente do IOGPU. O ONNX Runtime via OpenCL é um exemplo.
struct MacApiProcess {
	pid_t pid = 0;
	std::string name;
	std::string apis; // lista canônica: "Metal", "OpenCL", "Vulkan,OpenGL"...
};

// A varredura de regiões de memória de todos os processos é cara, então ela é
// incremental: cada amostra examina no máximo `batch` processos novos e os
// resultados ficam em cache enquanto o pid existir.
class MacApiProcessScanner {
  public:
	explicit MacApiProcessScanner(std::size_t batch = 16) : batch_(batch) {}

	const std::map<pid_t, MacApiProcess> &refresh(
	    const std::unordered_set<pid_t> &ignore);

  private:
	std::map<pid_t, MacApiProcess> entries_;
	std::set<pid_t> scanned_;
	std::size_t batch_;
};
