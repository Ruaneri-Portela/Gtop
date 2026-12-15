#pragma once
#include "core/model.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace gtop::gpu {
struct OpenClDevice {
    std::string name, vendor, version, driver, architecture;
    std::uint64_t memory = 0;
    unsigned units = 0, maxClock = 0;
};
std::vector<OpenClDevice> discoverOpenCl();
void integrateOpenCl(Sample &sample, const std::vector<OpenClDevice> &devices);
}
