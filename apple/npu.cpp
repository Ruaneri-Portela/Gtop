#include "npu.hpp"
#include "iokit.hpp"

AppleNPU::AppleNPU() {
	IOReport::try_load();
	if (!IOReport::lib_handle) return;
	auto group = IOReport::CopyChannelsInGroup(CFSTR("Energy Model"), nullptr, 0, 0, 0);
	if (!group) return;
	channels = CFDictionaryCreateMutableCopy(nullptr, 0, group);
	CFRelease(group);
	if (!channels) return;
	CFMutableDictionaryRef selected = nullptr;
	subscription = IOReport::CreateSubscription(nullptr, channels, &selected, 0, nullptr);
	if (selected) CFRelease(selected);
}

AppleNPU::~AppleNPU() {
	if (previous) CFRelease(previous);
	if (subscription) CFRelease(subscription);
	if (channels) CFRelease(channels);
}

static std::optional<double> aneJoules(CFDictionaryRef delta) {
	auto list = static_cast<CFArrayRef>(CFDictionaryGetValue(delta, CFSTR("IOReportChannels")));
	if (!list || CFGetTypeID(list) != CFArrayGetTypeID()) return {};
	std::optional<double> total;
	for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
		auto channel = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, i));
		if (!channel || CFGetTypeID(channel) != CFDictionaryGetTypeID()) continue;
		auto name = safe_cfstring_to_std_string(IOReport::ChannelGetChannelName(channel));
		if (!name || name->find("ANE Energy") == std::string::npos) continue;
		auto unit = safe_cfstring_to_std_string(IOReport::ChannelGetUnitLabel(channel));
		double scale;
		if (unit == "mJ") scale = 1e-3;
		else if (unit == "uJ" || unit == "µJ") scale = 1e-6;
		else if (unit == "nJ") scale = 1e-9;
		else return {};
		auto energy = IOReport::SimpleGetIntegerValue(channel, 0);
		if (energy < 0) return {};
		total = total.value_or(0) + energy * scale;
	}
	return total;
}

std::optional<double> AppleNPU::power() {
	if (!subscription) return {};
	auto sample = IOReport::CreateSamples(subscription, channels, nullptr);
	if (!sample) return {};
	auto now = Clock::now();
	auto delta = previous ? IOReport::CreateSamplesDelta(previous, sample, nullptr) : nullptr;
	if (previous) CFRelease(previous);
	previous = sample;
	double seconds = std::chrono::duration<double>(now - timestamp).count();
	timestamp = now;
	if (!delta) return {};
	auto energy = aneJoules(delta);
	CFRelease(delta);
	if (!energy || seconds <= 0) return {};
	return *energy / seconds;
}
