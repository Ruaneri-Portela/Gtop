#include "vendors.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace {
std::string vulkanInfo() {
	FILE *pipe = popen("timeout -k 1 3 vulkaninfo --summary 2>/dev/null", "r");
	if (!pipe) return {};
	char buffer[2048];
	std::string output;
	while (fgets(buffer, sizeof(buffer), pipe)) output += buffer;
	pclose(pipe);
	return output;
}
void trim(std::string &value) {
	auto first = value.find_first_not_of(" \t");
	auto last = value.find_last_not_of(" \t\r\n");
	value = first == std::string::npos ? "" : value.substr(first, last - first + 1);
}
}

std::vector<GpuDevice> discoverVulkanGpus() {
	static const std::vector<GpuDevice> cached = [] {
		std::vector<GpuDevice> devices;
		const char *disabled = std::getenv("GTOP_DISABLE_VULKANINFO");
		if (disabled && std::string(disabled) == "1") return devices;
		std::istringstream input(vulkanInfo());
		std::string line, type;
		bool inGpu = false;
		GpuDevice current;
		auto append = [&] {
			if (!inGpu || type.find("GPU") == std::string::npos ||
			    type.find("CPU") != std::string::npos)
				return;
			current.pci = "Vulkan " + current.vendorId + ":" + current.deviceId;
			devices.push_back(current);
		};
		while (std::getline(input, line)) {
		if (line.rfind("GPU", 0) == 0 && line.find(':') != std::string::npos) {
			append();
			inGpu = true;
			current = {};
			current.driver = "Vulkan";
			type.clear();
			continue;
		}
		if (!inGpu) continue;
		auto equal = line.find('=');
		if (equal == std::string::npos) continue;
		auto key = line.substr(0, equal);
		auto value = line.substr(equal + 1);
		trim(key);
		trim(value);
		if (key == "deviceName") current.name = value;
		else if (key == "vendorID") {
			current.vendorId = value;
			if (value == "0x8086") current.vendor = "Intel";
			else if (value == "0x10de") current.vendor = "NVIDIA";
			else if (value == "0x1002") current.vendor = "AMD";
			else if (value == "0x14e4") current.vendor = "Broadcom";
			else current.vendor = "Vendor " + value;
		} else if (key == "deviceID") current.deviceId = value;
		else if (key == "deviceType") type = value;
		else if (key == "driverName") current.driver = value + " / Vulkan";
		}
		append();
		return devices;
	}();
	return cached;
}
