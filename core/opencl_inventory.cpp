#include "core/opencl_inventory.hpp"
#include "core/gpu_arch.hpp"
#include "core/format.hpp"
#include <algorithm>
#include <cstdlib>
#include <utility>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#define CL_CALL __stdcall
#else
#include <dlfcn.h>
#define CL_CALL
#endif

namespace gtop::gpu {
namespace {
// Stable OpenCL discovery ABI: no SDK, contexts or kernels.
using Id = void *;
using UInt = std::uint32_t;
using ULong = std::uint64_t;
using Int = std::int32_t;
using Platforms = Int (CL_CALL *)(UInt, Id *, UInt *);
using Devices = Int (CL_CALL *)(Id, ULong, UInt, Id *, UInt *);
using Info = Int (CL_CALL *)(Id, UInt, size_t, void *, size_t *);
struct Library {
#ifdef _WIN32
    HMODULE handle = LoadLibraryExW(L"OpenCL.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    ~Library() { if (handle) FreeLibrary(handle); }
    template<class T> T symbol(const char *name) const {
        return handle ? reinterpret_cast<T>(GetProcAddress(handle, name)) : nullptr;
    }
#else
#ifdef __APPLE__
    void *handle = dlopen("/System/Library/Frameworks/OpenCL.framework/OpenCL", RTLD_LAZY | RTLD_LOCAL);
#else
    void *handle = dlopen("libOpenCL.so.1", RTLD_LAZY | RTLD_LOCAL);
#endif
    ~Library() { if (handle) dlclose(handle); }
    template<class T> T symbol(const char *name) const {
        return handle ? reinterpret_cast<T>(dlsym(handle, name)) : nullptr;
    }
#endif
};
std::string readString(Info info, Id device, UInt key) {
    size_t size = 0;
    if (info(device, key, 0, nullptr, &size) || !size || size > 65536) return {};
    std::string result(size, '\0');
    if (info(device, key, size, result.data(), nullptr)) return {};
    const auto end = result.find('\0');
    if (end != std::string::npos) result.resize(end);
    return result;
}
template<class T> T readValue(Info info, Id device, UInt key) {
    T value{};
    return info(device, key, sizeof(value), &value, nullptr) == 0 ? value : T{};
}
std::string normalized(const std::string &value) {
    std::string result;
    for (unsigned char c : lower(value)) if (std::isalnum(c)) result += static_cast<char>(c);
    return result;
}
bool sameName(const std::string &left, const std::string &right) {
    const auto a = normalized(left), b = normalized(right);
    return !a.empty() && a == b;
}
bool genericName(const GpuInfo &gpu) {
    return has(lower(gpu.name), "gpu (") || has(gpu.name, "[0x") ||
        gpu.name.empty() || gpu.name == "Undefined" || gpu.name == gpu.vendor;
}
}
std::vector<OpenClDevice> discoverOpenCl() {
    std::vector<OpenClDevice> result;
    const char *disabled = std::getenv("GTOP_DISABLE_OPENCL");
    if (disabled && std::string(disabled) == "1") return result;
    // Keep the loader resident: some ICDs have driver-owned background state.
    static const Library lib;
    const auto platforms = lib.symbol<Platforms>("clGetPlatformIDs");
    const auto devices = lib.symbol<Devices>("clGetDeviceIDs");
    const auto info = lib.symbol<Info>("clGetDeviceInfo");
    if (!platforms || !devices || !info) return result;
    UInt count = 0;
    if (platforms(0, nullptr, &count) || count == 0 || count > 256) return result;
    std::vector<Id> platformIds(count);
    if (platforms(count, platformIds.data(), nullptr)) return result;
    for (auto platform : platformIds) {
        UInt n = 0;
        if (devices(platform, 1ULL << 2, 0, nullptr, &n) || !n || n > 256) continue;
        std::vector<Id> ids(n);
        if (devices(platform, 1ULL << 2, n, ids.data(), nullptr)) continue;
        for (auto id : ids) {
            if (!readValue<UInt>(info, id, 0x1027)) continue; // CL_DEVICE_AVAILABLE
            OpenClDevice d;
            d.name = readString(info, id, 0x102b);
            d.vendor = vendor(readString(info, id, 0x102c), readValue<UInt>(info, id, 0x1001));
            if (d.vendor.empty() || d.name.empty()) continue; // no Adreno or CPU path
            d.version = readString(info, id, 0x102f);
            d.driver = readString(info, id, 0x102d);
            d.units = readValue<UInt>(info, id, 0x1002);
            d.maxClock = readValue<UInt>(info, id, 0x100c);
            d.memory = readValue<ULong>(info, id, 0x101f);
            d.architecture = architecture(d.vendor, d.name);
            result.push_back(std::move(d));
        }
    }
    return result;
}

void integrateOpenCl(Sample &sample, const std::vector<OpenClDevice> &devices) {
    // Match exact names or a single generic native adapter of the same family.
    // Do not guess physical identity when several adapters share a name.
    const size_t nativeCount = sample.gpus.size();
    for (const auto &d : devices) {
        if (d.vendor != "Intel" && d.vendor != "NVIDIA" &&
            d.vendor != "AMD" && d.vendor != "Apple") continue;
        std::vector<size_t> sameVendor, matches;
        for (size_t i = 0; i < nativeCount; ++i) {
            const auto &g = sample.gpus[i];
            if (vendor(g.vendor) != d.vendor) continue;
            sameVendor.push_back(i);
            if (sameName(g.name, d.name)) matches.push_back(i);
        }
        const auto sameDeviceCount = std::count_if(devices.begin(), devices.end(),
            [&](const OpenClDevice &other) { return other.vendor == d.vendor && sameName(other.name, d.name); });
        const auto vendorCount = std::count_if(devices.begin(), devices.end(),
            [&](const OpenClDevice &other) { return other.vendor == d.vendor; });
        if (matches.empty() && sameVendor.size() == 1 && vendorCount == 1) {
            const auto &g = sample.gpus[sameVendor.front()];
            if ((genericName(g) || d.vendor == "Apple") &&
                !d.architecture.empty() && g.architecture == d.architecture)
                matches = sameVendor;
        }
        if (sameDeviceCount != 1 || matches.size() > 1) continue;
        GpuInfo *gpu = nullptr;
        if (matches.size() == 1) {
            gpu = &sample.gpus[matches.front()];
        } else if (sameVendor.empty() && !d.architecture.empty()) {
            GpuInfo g;
            g.name = d.name; g.vendor = d.vendor;
            g.architecture = d.architecture; g.driver = d.driver;
            g.technology = "OpenCL";
            g.adapterId = "OpenCL:" + d.vendor + ":" + d.name;
            g.notes.push_back("OpenCL discovery only; live GPU utilization and per-process telemetry N/A");
            sample.gpus.push_back(std::move(g));
            gpu = &sample.gpus.back();
        }
        if (!gpu) continue;
        if (gpu->architecture.empty()) gpu->architecture = d.architecture;
        if (!d.version.empty()) gpu->metrics.push_back({"OpenCL", d.version});
        if (d.units) gpu->metrics.push_back({"CL compute units", std::to_string(d.units)});
        if (d.maxClock) gpu->metrics.push_back({"CL max clock", fmt::mhz(d.maxClock)});
        if (d.memory) gpu->metrics.push_back({"CL global mem", fmt::mib(static_cast<double>(d.memory) / 1048576.0)});
    }
}
} // namespace gtop::gpu
