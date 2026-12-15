#pragma once

#include <memory>
#include <vector>

namespace gtop::win {

// Telemetria obtida do Sysman do Level Zero (Intel), quando o driver expõe.
struct LevelZeroReading {
	double clockMHz = -1;
	double maxClockMHz = -1, memoryClockMHz = -1, maxMemoryClockMHz = -1;
	double memoryTemperatureC = -1, voltageV = -1;
	double temperatureC = -1;
	double powerW = -1;
};

// Uma leitura por dispositivo Level Zero, na ordem do driver.
class LevelZeroQuery {
public:
	LevelZeroQuery();
	~LevelZeroQuery();
	LevelZeroQuery(const LevelZeroQuery &) = delete;
	LevelZeroQuery &operator=(const LevelZeroQuery &) = delete;

	std::vector<LevelZeroReading> read();

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace gtop::win
