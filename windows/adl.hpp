#pragma once
#include <memory>
namespace gtop::win {
struct AdlReading {
    double busy = -1, temperature = -1, hotspot = -1, clock = -1,
           memoryClock = -1, memoryBusy = -1, fanRpm = -1,
           boardPower = -1, asicPower = -1;
    bool available() const {
        return busy >= 0 || temperature >= 0 || hotspot >= 0 || clock >= 0 ||
               memoryClock >= 0 || memoryBusy >= 0 || fanRpm >= 0 ||
               boardPower >= 0 || asicPower >= 0;
    }
};
class AdlQuery {
public:
    AdlQuery();
    ~AdlQuery();
    AdlQuery(const AdlQuery &) = delete;
    AdlQuery &operator=(const AdlQuery &) = delete;
    AdlReading read(unsigned device, unsigned subsystem);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
