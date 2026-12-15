#pragma once
#include <CoreFoundation/CoreFoundation.h>
#include <chrono>
#include <optional>

class AppleNPU {
	using Clock = std::chrono::steady_clock;
	CFMutableDictionaryRef channels = nullptr;
	CFTypeRef subscription = nullptr;
	CFDictionaryRef previous = nullptr;
	Clock::time_point timestamp;

public:
	AppleNPU();
	~AppleNPU();
	AppleNPU(const AppleNPU &) = delete;
	AppleNPU &operator=(const AppleNPU &) = delete;
	std::optional<double> power();
};
