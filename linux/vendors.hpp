#pragma once

#include "core/model.hpp"
#include "filesystem.hpp"

#include <string>
#include <vector>

struct GpuDevice {
	gtopfs::path path;
	std::string name, driver, vendor, pci, vendorId, deviceId;
	gtopfs::path cardPath; // /sys/class/drm/cardN, quando existir
};

struct NvidiaProcess {
	std::string pid, name, memoryMiB, apis, gpuPercent = "N/A";
	std::string encoder = "N/A", decoder = "N/A";
};

void intelMetrics(const GpuDevice &gpu, std::vector<gtop::Metric> &metrics);

void refreshNvidiaData();
std::vector<GpuDevice> discoverNvidiaGpus();
std::vector<GpuDevice> discoverVulkanGpus();

std::vector<GpuDevice> discoverJetsonGpus();
void jetsonMetrics(const GpuDevice &gpu, std::vector<gtop::Metric> &metrics);

void videoCoreTables(const GpuDevice &gpu, std::vector<gtop::Table> &tables,
                     std::vector<gtop::Metric> &metrics);

void nvidiaMetrics(const GpuDevice &gpu, std::vector<gtop::Metric> &metrics);
std::vector<NvidiaProcess> nvidiaProcesses(const GpuDevice &gpu);
