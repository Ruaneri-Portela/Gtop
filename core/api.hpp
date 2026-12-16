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

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace gtop::api {

// Nome canônico de uma API/runtime. A mesma API aparece como "libvulkan.so",
// "Vulkan" ou "vulkan" nos mapas de bibliotecas, no PDH e no IOKit; a coluna
// ENGINES deve mostrar sempre o mesmo nome.
inline std::string canonical(std::string_view raw) {
	std::string lowered(raw);
	std::transform(lowered.begin(), lowered.end(), lowered.begin(),
	               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	const auto has = [&](const char *needle) {
		return lowered.find(needle) != std::string::npos;
	};

	if (has("metal.framework") || has("metalperformance") || has("metallib") ||
	    has("agxmetal") || has("libmetal") || lowered == "metal")
		return "Metal";
	if (has("vulkan") || has("moltenvk")) return "Vulkan";
	if (has("opencl.framework") || has("libopencl") || lowered == "opencl")
		return "OpenCL";
	if (has("opengl.framework") || has("libopengl") || has("libglx") ||
	    has("libgl.dylib") || lowered == "gl" || lowered == "opengl")
		return "OpenGL";
	if (has("egl.framework") || has("libegl") || lowered == "egl") return "EGL";
	if (has("direct3d") || has("d3d") || has("dxgi")) return "Direct3D";
	if (has("libcuda") || has("cuda.framework") || lowered == "cuda") return "CUDA";
	if (has("libze_loader") || has("level zero") || has("level_zero"))
		return "Level Zero";
	if (has("rocm") || has("libamdhip") || lowered == "rocm") return "ROCm";
	if (has("webgpu")) return "WebGPU";
	if (has("nvml") || has("libnvidia-ml")) return "NVML";
	if (has("nvapi")) return "NVAPI";

	// Placeholders: não são API nenhuma.
	if (has("api only") || has("nvidia-smi") || lowered == "n/a" || lowered == "na" ||
	    lowered == "gpu" || lowered == "?" || lowered == "unknown")
		return {};

	std::string trimmed(raw);
	const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
	trimmed.erase(trimmed.begin(),
	              std::find_if(trimmed.begin(), trimmed.end(), notSpace));
	trimmed.erase(std::find_if(trimmed.rbegin(), trimmed.rend(), notSpace).base(),
	              trimmed.end());
	// Caminhos de bibliotecas que não reconhecemos não são API: devolver o
	// caminho inteiro encheria a coluna com lixo.
	if (trimmed.find('/') != std::string::npos || trimmed.size() > 24) return {};
	return trimmed;
}

// Formato padrão da coluna API em todos os portes: uma lista canônica,
// separada por vírgulas. Ex.: "Vulkan,OpenGL".
inline std::string canonicalList(const std::string &raw) {
	std::vector<std::string> names;
	size_t start = 0;
	while (start <= raw.size()) {
		const size_t end = raw.find_first_of(",;|", start);
		const std::string token =
		    raw.substr(start, end == std::string::npos ? std::string::npos : end - start);
		const std::string name = canonical(token);
		if (!name.empty() &&
		    std::find(names.begin(), names.end(), name) == names.end())
			names.push_back(name);
		if (end == std::string::npos) break;
		start = end + 1;
	}
	std::string result;
	for (const auto &name : names) {
		if (!result.empty()) result += ",";
		result += name;
	}
	return result.empty() ? "N/A" : result;
}

// Engines de hardware que uma API usa. O macOS não expõe contadores de engine
// por processo (o AppUsage do IOGPU só tem API e tempo acumulado), e no
// Windows/Linux um processo pode não ter contador; nesses casos a coluna
// ENGINES é derivada da API em vez de ficar N/A.
inline std::string enginesForApi(const std::string &apis) {
	const std::string list = canonicalList(apis);
	std::vector<std::string> engines;
	const auto add = [&](const char *engine) {
		if (std::find(engines.begin(), engines.end(), engine) == engines.end())
			engines.push_back(engine);
	};
	size_t start = 0;
	while (start <= list.size()) {
		const size_t end = list.find(',', start);
		const std::string token =
		    list.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (token == "Metal" || token == "Vulkan" || token == "Direct3D" ||
		    token == "WebGPU") {
			add("3D");
			add("Compute");
		} else if (token == "OpenGL" || token == "EGL") {
			add("3D");
		} else if (token == "OpenCL" || token == "CUDA" || token == "Level Zero" ||
		           token == "ROCm") {
			add("Compute");
		} else if (token == "NVML" || token == "NVAPI") {
			add("GPU");
		}
		if (end == std::string::npos) break;
		start = end + 1;
	}
	if (engines.empty()) return "GPU";
	std::string result;
	for (const auto &engine : engines) {
		if (!result.empty()) result += ",";
		result += engine;
	}
	return result;
}

} // namespace gtop::api
