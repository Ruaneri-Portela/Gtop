#include "core/api.hpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
	if (!condition) {
		std::printf("FAIL: %s\n", what.c_str());
		++failures;
	}
}

void checkEqual(const std::string &actual, const std::string &expected,
                const std::string &what) {
	check(actual == expected,
	      what + " (obtido: \"" + actual + "\", esperado: \"" + expected + "\")");
}

} // namespace

int main() {
	using gtop::api::canonical;
	using gtop::api::canonicalList;
	using gtop::api::enginesForApi;

	checkEqual(canonical("libvulkan.so"), "Vulkan", "vulkan por biblioteca");
	checkEqual(canonical("Metal"), "Metal", "metal");
	checkEqual(canonical("libGLX"), "OpenGL", "opengl via GLX");
	checkEqual(canonical("libOpenCL"), "OpenCL", "opencl");
	checkEqual(canonical("Direct3D 11"), "Direct3D", "direct3d");
	checkEqual(canonical("libcuda"), "CUDA", "cuda");
	checkEqual(canonical("libze_loader"), "Level Zero", "level zero");
	checkEqual(canonical("API only"), "", "placeholder api only");
	checkEqual(canonical("N/A"), "", "placeholder n/a");
	checkEqual(canonical("GPU"), "", "placeholder gpu");

	checkEqual(canonicalList("Vulkan,OpenGL,libcuda"), "Vulkan,OpenGL,CUDA",
	           "lista normalizada");
	checkEqual(canonicalList("Metal,Metal,Metal"), "Metal", "deduplicada");
	checkEqual(canonicalList("Vulkan;OpenCL|OpenGL"), "Vulkan,OpenCL,OpenGL",
	           "separadores mistos");
	checkEqual(canonicalList(""), "N/A", "lista vazia");
	checkEqual(canonicalList("API only,nvidia-smi"), "N/A", "só placeholders");

	checkEqual(enginesForApi("Metal"), "3D,Compute", "engines de Metal");
	checkEqual(enginesForApi("OpenCL"), "Compute", "engines de OpenCL");
	checkEqual(enginesForApi("OpenGL"), "3D", "engines de OpenGL");
	checkEqual(enginesForApi("Vulkan,OpenGL"), "3D,Compute", "engines sem duplicar");
	checkEqual(enginesForApi("CUDA"), "Compute", "engines de CUDA");
	checkEqual(enginesForApi("NVML"), "GPU", "engines de NVML");
	checkEqual(enginesForApi("N/A"), "GPU", "sem API nunca fica N/A");
	checkEqual(enginesForApi(""), "GPU", "lista vazia de API");

	if (failures == 0) std::printf("Api: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
