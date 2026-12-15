/* Copyright 2026 Ruaneri Portela (ruaneriportela@outlook.com)

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

           http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/
#include "clpc.hpp"

#include <IOKit/IOKitLib.h>
#include <sys/sysctl.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "iokit.hpp"

namespace {

constexpr int64_t kUnitNanoJoule = (3LL << 56) | (118LL << 32);
constexpr int64_t kChannelTypeSimple = 1 | (2 << 16) | (1LL << 32);
constexpr size_t kRailCount = 6;

int osMajorVersion() {
	char buffer[64]{};
	size_t size = sizeof(buffer);
	if (sysctlbyname("kern.osproductversion", buffer, &size, nullptr, 0) != 0)
		return 0;
	return std::atoi(buffer);
}

size_t railIndex(gtop::apple::ClpcRail rail) {
	return static_cast<size_t>(rail);
}

// Descreve um relatório CLPC como o IOReport descreve um canal do legend,
// para poder assinar um contador que o driver não anuncia.
CFMutableDictionaryRef makeChannel(uint64_t driver,
                                   const gtop::apple::ClpcReport &report) {
	const int64_t reportId = static_cast<int64_t>(report.id);
	CFNumberRef idNumber =
	    CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &reportId);
	const int64_t channelType = kChannelTypeSimple;
	CFNumberRef typeNumber =
	    CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &channelType);
	CFStringRef name =
	    CFStringCreateWithCString(kCFAllocatorDefault, report.name, kCFStringEncodingUTF8);

	CFMutableArrayRef legend = CFArrayCreateMutable(kCFAllocatorDefault, 3,
	                                               &kCFTypeArrayCallBacks);
	CFArrayAppendValue(legend, idNumber);
	CFArrayAppendValue(legend, typeNumber);
	CFArrayAppendValue(legend, name);
	CFRelease(idNumber);
	CFRelease(typeNumber);
	CFRelease(name);

	CFNumberRef unitNumber =
	    CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &kUnitNanoJoule);
	CFMutableDictionaryRef info = CFDictionaryCreateMutable(
	    kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks,
	    &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(info, CFSTR("IOReportChannelUnit"), unitNumber);
	CFRelease(unitNumber);

	const int64_t driverId = static_cast<int64_t>(driver);
	CFNumberRef driverNumber =
	    CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &driverId);

	CFMutableDictionaryRef channel = CFDictionaryCreateMutable(
	    kCFAllocatorDefault, 6, &kCFTypeDictionaryKeyCallBacks,
	    &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(channel, CFSTR("DriverID"), driverNumber);
	CFDictionarySetValue(channel, CFSTR("DriverName"), CFSTR("AppleCLPC"));
	CFDictionarySetValue(channel, CFSTR("IOReportGroupName"), CFSTR("CLPC"));
	CFDictionarySetValue(channel, CFSTR("IOReportSubGroupName"),
	                     CFSTR("Energy Counters"));
	CFDictionarySetValue(channel, CFSTR("IOReportChannelInfo"), info);
	CFDictionarySetValue(channel, CFSTR("LegendChannel"), legend);
	CFRelease(driverNumber);
	CFRelease(info);
	CFRelease(legend);
	return channel;
}

CFMutableDictionaryRef makeChannels(const std::vector<ClpcSampler::Wanted> &wanted) {
	CFMutableArrayRef array =
	    CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
	for (const auto &entry : wanted) {
		CFMutableDictionaryRef channel = makeChannel(entry.driver, entry.report);
		CFArrayAppendValue(array, channel);
		CFRelease(channel);
	}
	CFMutableDictionaryRef channels = CFDictionaryCreateMutable(
	    kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks,
	    &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(channels, CFSTR("IOReportChannels"), array);
	CFRelease(array);
	return channels;
}

} // namespace

ClpcSampler::ClpcSampler() {
	IOReport::try_load();
	if (!IOReport::lib_handle) return;
	const int major = osMajorVersion();
	if (major != 27) return;

	io_iterator_t iterator = 0;
	CFMutableDictionaryRef matching = IOServiceMatching("AppleCLPC");
	if (!matching) return;
	if (IOServiceGetMatchingServices(kIOMainPortDefault, matching, &iterator) !=
	    KERN_SUCCESS)
		return;

	std::vector<Wanted> wanted;
	io_object_t entry = 0;
	while ((entry = IOIteratorNext(iterator)) != 0) {
		uint64_t driver = 0;
		if (IORegistryEntryGetRegistryEntryID(entry, &driver) == KERN_SUCCESS) {
			CFMutableDictionaryRef properties = nullptr;
			if (IORegistryEntryCreateCFProperties(entry, &properties, kCFAllocatorDefault,
			                                     0) == KERN_SUCCESS &&
			    properties) {
				const auto bundle = safe_cfdictionary_to_std_string(
				    properties, CFSTR("CFBundleIdentifier"));
				if (bundle) {
					for (const auto &report : gtop::apple::clpcEnergyReports(*bundle,
					                                                        major))
						wanted.push_back({driver, report});
				}
				CFRelease(properties);
			}
		}
		IOObjectRelease(entry);
	}
	IOObjectRelease(iterator);

	if (!wanted.empty()) subscribe(wanted);
}

ClpcSampler::~ClpcSampler() { reset(); }

void ClpcSampler::reset() {
	if (previous_) {
		CFRelease(previous_);
		previous_ = nullptr;
	}
	if (subscription_) {
		CFRelease(subscription_);
		subscription_ = nullptr;
	}
	if (channels_) {
		CFRelease(channels_);
		channels_ = nullptr;
	}
	delivered_.clear();
}

bool ClpcSampler::subscribe(const std::vector<Wanted> &wanted) {
	if (wanted.empty()) return false;

	CFMutableDictionaryRef channels = makeChannels(wanted);
	CFMutableDictionaryRef subscribed = nullptr;
	CFTypeRef subscription =
	    IOReport::CreateSubscription(nullptr, channels, &subscribed, 0, nullptr);
	if (subscribed) CFRelease(subscribed);
	if (!subscription) {
		CFRelease(channels);
		return false;
	}

	// Um canal com formato diferente do descrito faz o delta falhar para a
	// assinatura inteira; só mantemos os relatórios que realmente chegam.
	CFDictionaryRef first = IOReport::CreateSamples(subscription, channels, nullptr);
	CFDictionaryRef second = IOReport::CreateSamples(subscription, channels, nullptr);
	bool usable = false;
	std::vector<Wanted> delivered;
	if (first && second) {
		CFDictionaryRef delta = IOReport::CreateSamplesDelta(first, second, nullptr);
		if (delta) {
			usable = true;
			CFArrayRef list = static_cast<CFArrayRef>(
			    CFDictionaryGetValue(second, CFSTR("IOReportChannels")));
			if (list && CFGetTypeID(list) == CFArrayGetTypeID()) {
				for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
					auto channel = static_cast<CFDictionaryRef>(
					    CFArrayGetValueAtIndex(list, i));
					if (!channel || CFGetTypeID(channel) != CFDictionaryGetTypeID())
						continue;
					const auto group = safe_cfstring_to_std_string(
					    IOReport::ChannelGetGroup(channel));
					if (!group || *group != "CLPC") continue;
					const uint64_t id = IOReport::ChannelGetChannelID(channel);
					const auto match = std::find_if(
					    wanted.begin(), wanted.end(), [id, &delivered](const Wanted &entry) {
						    return entry.report.id == id &&
						           std::none_of(delivered.begin(), delivered.end(),
						                        [id](const Wanted &seen) {
							                        return seen.report.id == id;
						                        });
					    });
					if (match != wanted.end()) delivered.push_back(*match);
				}
			}
			CFRelease(delta);
		}
	}
	if (first) CFRelease(first);
	if (second) CFRelease(second);

	if (!usable || delivered.empty()) {
		CFRelease(subscription);
		CFRelease(channels);
		return false;
	}

	if (delivered.size() < wanted.size()) {
		CFRelease(subscription);
		CFRelease(channels);
		return subscribe(delivered);
	}

	previous_ = IOReport::CreateSamples(subscription, channels, nullptr);
	timestamp_ = Clock::now();
	subscription_ = subscription;
	channels_ = channels;
	delivered_ = std::move(delivered);
	return true;
}

ClpcRails ClpcSampler::sample() {
	ClpcRails rails;
	if (!subscription_ || !channels_) return rails;

	CFDictionaryRef current =
	    IOReport::CreateSamples(subscription_, channels_, nullptr);
	if (!current) return rails;

	const auto now = Clock::now();
	const double seconds =
	    std::chrono::duration<double>(now - timestamp_).count();
	// Um delta de poucos microssegundos pode ser zero por granularidade do
	// contador. Não consome a amostra: a próxima chamada cobre o intervalo
	// inteiro e devolve uma medida de verdade em vez de 0 W.
	if (seconds < 0.05) {
		CFRelease(current);
		return rails;
	}
	CFDictionaryRef delta =
	    previous_ ? IOReport::CreateSamplesDelta(previous_, current, nullptr) : nullptr;
	if (previous_) CFRelease(previous_);
	previous_ = current;
	timestamp_ = now;

	if (!delta) return rails;

	double sums[kRailCount]{};
	bool seen[kRailCount]{};
	CFArrayRef list = static_cast<CFArrayRef>(
	    CFDictionaryGetValue(delta, CFSTR("IOReportChannels")));
	if (list && CFGetTypeID(list) == CFArrayGetTypeID()) {
		for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
			auto channel =
			    static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, i));
			if (!channel || CFGetTypeID(channel) != CFDictionaryGetTypeID()) continue;
			const auto group =
			    safe_cfstring_to_std_string(IOReport::ChannelGetGroup(channel));
			if (!group || *group != "CLPC") continue;
			const uint64_t id = IOReport::ChannelGetChannelID(channel);
			const auto match = std::find_if(
			    delivered_.begin(), delivered_.end(),
			    [id](const Wanted &entry) { return entry.report.id == id; });
			if (match == delivered_.end()) continue;
			const int64_t value = IOReport::SimpleGetIntegerValue(channel, 0);
			if (value < 0) continue;
			const size_t index = railIndex(match->report.rail);
			sums[index] += static_cast<double>(value);
			seen[index] = true;
		}
	}
	CFRelease(delta);

	if (seconds <= 0.0) return rails;
	const auto assign = [&](std::optional<double> &out, size_t index) {
		if (seen[index]) out = sums[index] / 1e9 / seconds;
	};
	assign(rails.cpu, railIndex(gtop::apple::ClpcRail::Cpu));
	assign(rails.gpu, railIndex(gtop::apple::ClpcRail::Gpu));
	assign(rails.ane, railIndex(gtop::apple::ClpcRail::Ane));
	assign(rails.dram, railIndex(gtop::apple::ClpcRail::Dram));
	assign(rails.dcs, railIndex(gtop::apple::ClpcRail::Dcs));
	assign(rails.package, railIndex(gtop::apple::ClpcRail::Package));
	rails.available = rails.cpu || rails.gpu || rails.ane || rails.dram ||
	                  rails.dcs || rails.package;
	return rails;
}
