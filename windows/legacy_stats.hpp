#pragma once
#include <windows.h>
#include <string>
#include <map>
#include <chrono>
#include <cstdint>
namespace gtop::win {
struct LegacyReading {
    double busy = -1, dedicatedMiB = -1, apertureMiB = -1;
    std::map<unsigned, double> engines;
    double temperature = -1, fanRpm = -1, memoryClock = -1, maxMemoryClock = -1;
    std::map<unsigned, std::pair<double,double>> nodeClocks;
};
class LegacyStats {
public:
    LegacyReading sample(LUID luid, const std::wstring &key);
private:
    struct Previous { uint64_t ticks; std::chrono::steady_clock::time_point time; };
    std::map<std::pair<std::wstring,unsigned>, Previous> previous_;
};
}
