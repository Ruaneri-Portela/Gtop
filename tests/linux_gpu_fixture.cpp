#include "core/provider.hpp"
#include "linux/vendors.hpp"
#include "tui/renderer.hpp"
#include "tui/theme.hpp"

#include <chrono>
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
	const auto second = provider->sample();

	gtop::tui::Renderer renderer(140, 1000, gtop::theme::Theme(false, true), false);
	renderer.observe(first);
	renderer.observe(second);
	gtop::tui::ViewState view;
	view.sampleNumber = 2;
	const std::string output = renderer.render(second, view);

	require(output.find("Broadcom") != std::string::npos,
	        "V3D GPU should be identified as Broadcom");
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

	std::cout << "PASS: V3D discovery, queue utilization, fdinfo process/API, and Jetson devfreq fixture\n";
	fs::remove_all(root);
	return 0;
}
