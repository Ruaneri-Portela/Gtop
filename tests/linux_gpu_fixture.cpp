#include "core/provider.hpp"
#include "linux/vendors.hpp"
#include "tui/renderer.hpp"
#include "tui/theme.hpp"

#include <chrono>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace fs = gtopfs;

namespace {
void write(const fs::path &path, const std::string &contents) {
	fs::create_directories(path.parent_path());
	std::ofstream file(path);
	file << contents;
}
void require(bool condition, const char *message) {
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
		std::exit(1);
	}
}
} // namespace

int main() {
	const auto root = fs::temp_directory_path() /
		("gtop-linux-fixture-" + std::to_string(
			std::chrono::steady_clock::now().time_since_epoch().count()));
	const auto sys = root / "sys";
	const auto proc = root / "proc";
	fs::create_directories(sys / "devices/platform/v3d0");
	fs::create_directories(sys / "bus/platform/drivers/v3d");
	fs::create_directories(sys / "class/drm/card7");
	fs::create_directory_symlink(sys / "devices/platform/v3d0",
	                             sys / "class/drm/card7/device");
	fs::create_directory_symlink(sys / "bus/platform/drivers/v3d",
	                             sys / "devices/platform/v3d0/driver");
	write(sys / "devices/platform/v3d0/device", "0x1234\n");
	fs::create_directories(sys / "devices/platform/gpu");
	fs::create_directories(sys / "bus/platform/drivers/vc4-drm");
	fs::create_directories(sys / "class/drm/card8");
	fs::create_directory_symlink(sys / "devices/platform/gpu",
	                             sys / "class/drm/card8/device");
	fs::create_directory_symlink(sys / "bus/platform/drivers/vc4-drm",
	                             sys / "devices/platform/gpu/driver");
	fs::create_directories(sys / "class/devfreq/17000000.gpu");
	write(sys / "class/devfreq/17000000.gpu/name", "gpu\n");
	write(sys / "class/devfreq/17000000.gpu/load", "420\n");
	write(sys / "class/devfreq/17000000.gpu/cur_freq", "800000000\n");
	write(sys / "class/devfreq/17000000.gpu/max_freq", "900000000\n");
	write(proc / "2200/comm", "fixture-jetson\n");
	write(proc / "2200/maps", "7f0000-7f1000 r-xp 0 00:00 0 /usr/lib/libvulkan.so.1\n");
	write(proc / "2200/fdinfo/4",
	      "drm-driver: tegra\ndrm-client-id: 19\ndrm-engine-gr3d: 200000000 ns\n"
	      "drm-memory-vram: 4096 KiB\n");
	fs::create_directories(proc / "2200/fd");
	fs::create_symlink("/dev/dri/renderD128", proc / "2200/fd/4");

	write(sys / "devices/platform/v3d0/gpu_stats",
	      "render 1000000000 10 100000000\n");
	write(proc / "1234/comm", "fixture-v3d\n");
	write(proc / "1234/maps", "7f0000-7f1000 r-xp 0 00:00 0 /usr/lib/libvulkan.so.1\n");
	write(proc / "1234/fdinfo/3",
	      "drm-driver: v3d\ndrm-client-id: 7\ndrm-engine-render: 100000000 ns\n"
	      "drm-memory-vram: 1024 KiB\n");
	fs::create_directories(proc / "1234/fd");
	fs::create_symlink("/dev/dri/card7", proc / "1234/fd/3");
	write(proc / "1235/comm", "fixture-v3d-child\n");
	write(proc / "1235/maps", "7f0000-7f1000 r-xp 0 00:00 0 /usr/lib/libvulkan.so.1\n");
	write(proc / "1235/fdinfo/3",
	      "drm-driver: v3d\ndrm-client-id: 7\ndrm-engine-render: 100000000 ns\n"
	      "drm-memory-vram: 1024 KiB\n");
	fs::create_directories(proc / "1235/fd");
	fs::create_symlink("/dev/dri/card7", proc / "1235/fd/3");

	const auto amd = sys / "devices/pci0000:00/0000:01:00.0";
	fs::create_directories(amd);
	fs::create_directories(sys / "class/drm/card9");
	fs::create_directories(sys / "bus/pci/drivers/amdgpu");
	fs::create_directory_symlink(amd, sys / "class/drm/card9/device");
	fs::create_directory_symlink(sys / "bus/pci/drivers/amdgpu", amd / "driver");
	write(amd / "vendor", "0x1002\n");
	write(amd / "device", "0x164e\n");
	write(amd / "pp_dpm_sclk", "0: 400Mhz\n1: 1600Mhz *\n2: 2200Mhz\n");
	write(amd / "pp_dpm_mclk", "0: 100Mhz\n1: 900Mhz *\n");
	write(amd / "gpu_busy_percent", "37\n");
	write(amd / "mem_busy_percent", "19\n");
	write(amd / "mem_info_vram_total", "4294967296\n");
	write(amd / "mem_info_vram_used", "1073741824\n");
	write(amd / "hwmon/hwmon1/temp1_input", "45000\n");
	write(amd / "hwmon/hwmon1/temp2_label", "junction\n");
	write(amd / "hwmon/hwmon1/temp2_input", "68000\n");
	write(amd / "hwmon/hwmon1/power1_average", "12000000\n");

	const auto intel = sys / "devices/pci0000:00/0000:00:02.0";
	fs::create_directories(intel);
	fs::create_directories(sys / "class/drm/card2");
	fs::create_directories(sys / "bus/pci/drivers/i915");
	fs::create_directory_symlink(intel, sys / "class/drm/card2/device");
	fs::create_directory_symlink(sys / "bus/pci/drivers/i915", intel / "driver");
	write(intel / "vendor", "0x8086\n");
	write(intel / "device", "0x0126\n");
	write(sys / "class/drm/card2/gt_RPn_freq_mhz", "650\n");
	write(sys / "class/drm/card2/gt_RP0_freq_mhz", "1100\n");
	write(sys / "kernel/debug/dri/2/i915_frequency_info", "Actual freq: 850 MHz\n");
	write(sys / "kernel/debug/dri/2/i915_gem_objects", "42 objects, 33554432 bytes\n");
	write(proc / "3300/comm", "fixture-intel");
	write(proc / "3300/fdinfo/3", "drm-driver: i915\ndrm-client-id: 90\ndrm-engine-capacity-render: 2\ndrm-cycles-render: 100\ndrm-total-cycles-render: 1000\ndrm-total-system: 65536 KiB\ndrm-resident-system: 32768 KiB\ndrm-memory-system: 32768 KiB\n");
	fs::create_directories(proc / "3300/fd");
	fs::create_symlink("/dev/dri/card2", proc / "3300/fd/3");
	setenv("GTOP_SYSFS_ROOT", sys.string().c_str(), 1);
	setenv("GTOP_PROC_ROOT", proc.string().c_str(), 1);
	setenv("GTOP_DISABLE_NVIDIA_SMI", "1", 1);
	setenv("GTOP_DISABLE_VULKANINFO", "1", 1);

	auto provider = gtop::createPlatformProvider();
	const auto first = provider->sample();
	write(sys / "devices/platform/v3d0/gpu_stats",
	      "render 2000000000 11 350000000\n");
	write(proc / "1234/fdinfo/3",
	      "drm-driver: v3d\ndrm-client-id: 7\ndrm-engine-render: 350000000 ns\n"
	      "drm-memory-vram: 2048 KiB\n");
	write(proc / "3300/fdinfo/3", "drm-driver: i915\ndrm-client-id: 90\ndrm-engine-capacity-render: 2\ndrm-cycles-render: 600\ndrm-total-cycles-render: 2000\ndrm-total-system: 65536 KiB\ndrm-resident-system: 32768 KiB\ndrm-memory-system: 32768 KiB\n");
	const auto second = provider->sample();

	gtop::tui::Renderer renderer(140, 1000, gtop::theme::Theme(false, true), false);
	renderer.observe(first);
	renderer.observe(second);
	gtop::tui::ViewState view;
	view.sampleNumber = 2;
	const std::string output = renderer.render(second, view);

	require(output.find("Broadcom") != std::string::npos,
	        "V3D GPU should be identified as Broadcom");
	require(std::count_if(second.gpus.begin(), second.gpus.end(),
	                     [](const gtop::GpuInfo &gpu) { return gpu.vendor == "Broadcom"; }) == 1,
	        "vc4-drm display node must not be counted as a second GPU alongside V3D");
	require(output.find("VideoCore queues") != std::string::npos,
	        "V3D queue table should be rendered");
	require(output.find("25.0%") != std::string::npos,
	        "V3D busy should use timestamp/runtime deltas");
	require(output.find("fixture-v3d") != std::string::npos,
	        "DRM fdinfo process should be listed");
	require(output.find("fixture-v3d-child") == std::string::npos,
	        "a forked duplicate DRM client must not be counted twice");
	require(output.find("1235") == std::string::npos,
	        "duplicate client should be attributed once to its oldest visible PID");
	require(output.find("Vulkan") != std::string::npos,
	        "process API should be detected from maps");
	require(output.find("100.0%") != std::string::npos,
	        "per-process engine-time utilization should be calculated");
	require(output.find("NVIDIA Jetson GPU") != std::string::npos,
	        "Jetson devfreq GPU should be discovered");
	require(output.find("420/1000") != std::string::npos,
	        "Jetson load should be displayed");
	require(output.find("fixture-jetson") != std::string::npos,
	        "Jetson tegra DRM fdinfo process should be associated with its GPU");

	const auto foundAmd = std::find_if(second.gpus.begin(), second.gpus.end(),
		[](const gtop::GpuInfo &gpu) { return gpu.vendor == "AMD"; });
	require(foundAmd != second.gpus.end(), "AMD adapter discovered");
	auto hasValue = [&](const std::string &value) {
		for (const auto &m : foundAmd->metrics) if (m.value == value) return true;
		return false;
	};
	require(hasValue("1600 MHz") && hasValue("2200 MHz") && hasValue("900 MHz"), "AMD clock state and maximum");
	require(hasValue("68 C") && hasValue("12.00 W"), "AMD hotspot and power");
	require(hasValue("1.0/4.0 GiB") && hasValue("19.0%"), "AMD memory and memory activity");
	const auto foundIntel = std::find_if(second.gpus.begin(), second.gpus.end(),
		[](const gtop::GpuInfo &gpu) { return gpu.name == "Intel HD Graphics 3000"; });
	require(foundIntel != second.gpus.end(), "HD3000 PCI discovery");
	require(foundIntel->architecture == "Gen6 / Sandy Bridge", "HD3000 Gen6");
	auto hasIntel = [&](const std::string &value) {
		for (const auto &m : foundIntel->metrics) if (m.value == value) return true;
		return false;
	};
	require(hasIntel("850 MHz") && hasIntel("650 MHz") && hasIntel("1100 MHz"), "legacy i915 frequency");
	require(hasIntel("32 MiB") && hasIntel("42"), "legacy GEM allocation");
	const auto intelProcess = std::find_if(foundIntel->processes.begin(), foundIntel->processes.end(),
		[](const gtop::ProcessRow &r) { return r.pid == "3300"; });
	require(intelProcess != foundIntel->processes.end(), "primary DRM node matches PCI adapter");
	require(intelProcess->memory == "32 MiB", "resident and legacy aliases not double counted");
	require(intelProcess->usage == 25.0, "cycle delta normalized by engine capacity");
	std::cout << "PASS: V3D discovery, queue utilization, fdinfo process/API, and Jetson devfreq fixture\n";
	fs::remove_all(root);
	return 0;
}
