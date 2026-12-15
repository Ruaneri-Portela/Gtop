#include "npu.hpp"

#include <chrono>

#include "energy.hpp"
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
	if (!subscription) return;
	// Primeira amostra guardada no construtor: a primeira chamada a power() já
	// tem um delta para medir em vez de devolver N/A.
	previous = IOReport::CreateSamples(subscription, channels, nullptr);
	timestamp = Clock::now();
}

AppleNPU::~AppleNPU() {
	if (previous) CFRelease(previous);
	if (subscription) CFRelease(subscription);
	if (channels) CFRelease(channels);
}

// Soma a energia dos canais do ANE. Neste Mac o canal se chama apenas "ANE"
// (o Energy Model também publica "ANE ..." em outros modelos), por isso o
// prefixo é o critério, como no mactop e no macpow.
static std::optional<int64_t> aneNanojoules(CFDictionaryRef delta) {
	auto list = static_cast<CFArrayRef>(CFDictionaryGetValue(delta, CFSTR("IOReportChannels")));
	if (!list || CFGetTypeID(list) != CFArrayGetTypeID()) return {};
	int64_t total = 0;
	bool found = false;
	for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
		auto channel = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, i));
		if (!channel || CFGetTypeID(channel) != CFDictionaryGetTypeID()) continue;
		auto name = safe_cfstring_to_std_string(IOReport::ChannelGetChannelName(channel));
		if (!name || name->rfind("ANE", 0) != 0) continue;
		auto unit = safe_cfstring_to_std_string(IOReport::ChannelGetUnitLabel(channel));
		const auto factor = gtop::apple::nanoJoulesPerUnit(unit.value_or(""));
		if (!factor) continue;
		auto energy = IOReport::SimpleGetIntegerValue(channel, 0);
		if (energy < 0) continue;
		total += static_cast<int64_t>(static_cast<double>(energy) * *factor);
		found = true;
	}
	if (!found) return {};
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
	auto energy = aneNanojoules(delta);
	CFRelease(delta);
	if (!energy) return {};
	const auto watts = gtop::apple::wattsFromEnergy(*energy, "nJ", seconds);
	if (!watts || *watts <= 0.0) return {};
	return watts;
}
