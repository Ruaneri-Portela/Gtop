#pragma once

#include <string>
#include <vector>

namespace gtop::win {

// Subconjunto do NVML carregado dinamicamente (sem SDK em tempo de build).
struct NvmlDevice {
	std::string name;
	double temperatureC = -1;
	double powerW = -1;
	double powerLimitW = -1;
	double graphicsClockMHz = -1;
	double memoryClockMHz = -1;
	double maxGraphicsClockMHz = -1;
	double maxMemoryClockMHz = -1;
	double gpuUtilization = -1;
	double memoryUtilization = -1;
	double encoderUtilization = -1;
	double decoderUtilization = -1;
	double memoryTotalMiB = -1;
	double memoryUsedMiB = -1;
	double fanPercent = -1;
	unsigned int pcieGeneration = 0;
	unsigned int pcieWidth = 0;
};

// Lista vazia quando nvml.dll não está disponível ou não há GPU NVIDIA.
std::vector<NvmlDevice> queryNvml();

} // namespace gtop::win
