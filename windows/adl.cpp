#define NOMINMAX
#include <windows.h>
#include "windows/adl.hpp"
#include "core/gpu_arch.hpp"
#include <cstdlib>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace gtop::win {
namespace {
// Read-only AMD Display Library ABI, documented by AMD GPUOpen:
// https://gpuopen-librariesandsdks.github.io/adl/
// No ADL SDK installation, tuning or privileged sensor writes required.
using Context = void *;
using Alloc = void * (__stdcall *)(int);
void * __stdcall allocate(int n) { return n > 0 ? std::malloc(static_cast<size_t>(n)) : nullptr; }
struct Adapter {
    int size, index;
    char udid[256];
    int bus, device, function, vendor;
    char name[256], display[256];
    int present, exists;
    char driverPath[256], driverPathExt[256], pnp[256];
    int osDisplayIndex;
};
struct Activity {
    int size, engineClock, memoryClock, voltage, busy, level,
        busSpeed, busLanes, maxLanes, reserved;
};
struct Temperature { int size, milliC; };
struct Fan { int size, speedType, speed, flags; };
struct Sensor { int supported, value; };
struct PMLog { int size; Sensor sensors[256]; };
static_assert(sizeof(Adapter) == 1572, "ADL AdapterInfo ABI");
static_assert(sizeof(Activity) == 40 && sizeof(PMLog) == 2052, "ADL telemetry ABI");

template<size_t N> std::string bounded(const char (&value)[N]) {
    size_t n = 0;
    while (n < N && value[n]) ++n;
    return std::string(value, n);
}
int hexField(const std::string &s, const char *prefix, size_t digits) {
    const auto pos = s.find(prefix);
    if (pos == std::string::npos) return -1;
    const auto start = pos + std::char_traits<char>::length(prefix);
    if (start + digits > s.size()) return -1;
    unsigned result = 0;
    for (size_t i = start; i < start + digits; ++i) {
        const char c = s[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else return -1;
        result = result * 16 + digit;
    }
    return static_cast<int>(result);
}
double sensor(const PMLog &log, unsigned id, int limit) {
    const auto &s = log.sensors[id];
    return s.supported == 1 && s.value >= 0 && s.value <= limit ? s.value : -1;
}
}

struct AdlQuery::Impl {
    HMODULE dll = nullptr;
    Context context = nullptr;
    bool legacy = false;
    template<class T> T get(const char *name) const {
        return dll ? reinterpret_cast<T>(GetProcAddress(dll, name)) : nullptr;
    }
    Impl() {
        dll = LoadLibraryExW(L"atiadlxx.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) dll = LoadLibraryExW(L"atiadlxy.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) return;
        const auto create = get<int (*)(Alloc, int, Context *)>("ADL2_Main_Control_Create");
        const auto destroy = get<int (*)(Context)>("ADL2_Main_Control_Destroy");
        if (create && destroy && create(allocate, 1, &context) == 0 && context) return;
        context = nullptr;
        const auto oldCreate = get<int (*)(Alloc, int)>("ADL_Main_Control_Create");
        const auto oldDestroy = get<int (*)()>("ADL_Main_Control_Destroy");
        legacy = oldCreate && oldDestroy && oldCreate(allocate, 1) == 0;
    }
    ~Impl() {
        if (context) get<int (*)(Context)>("ADL2_Main_Control_Destroy")(context);
        if (legacy) get<int (*)()>("ADL_Main_Control_Destroy")();
        if (dll) FreeLibrary(dll);
    }
    std::vector<Adapter> adapters() const {
        int n = 0;
        if (context) {
            const auto count = get<int (*)(Context, int *)>("ADL2_Adapter_NumberOfAdapters_Get");
            if (!count || count(context, &n)) return {};
        } else if (legacy) {
            const auto count = get<int (*)(int *)>("ADL_Adapter_NumberOfAdapters_Get");
            if (!count || count(&n)) return {};
        } else return {};
        if (n <= 0 || n > 250) return {};
        std::vector<Adapter> result(static_cast<size_t>(n));
        for (auto &a : result) a.size = sizeof(Adapter);
        const int bytes = n * static_cast<int>(sizeof(Adapter));
        if (context) {
            const auto info = get<int (*)(Context, Adapter *, int)>("ADL2_Adapter_AdapterInfo_Get");
            if (!info || info(context, result.data(), bytes)) return {};
        } else {
            const auto info = get<int (*)(Adapter *, int)>("ADL_Adapter_AdapterInfo_Get");
            if (!info || info(result.data(), bytes)) return {};
        }
        return result;
    }
    AdlReading sample(int index) const {
        AdlReading r;
        // PMLog: modern RDNA; sensor support bits and bounds are mandatory.
        if (context) {
            const auto query = get<int (*)(Context, int, PMLog *)>("ADL2_New_QueryPMLogData_Get");
            PMLog log{}; log.size = sizeof(log);
            if (query && query(context, index, &log) == 0) {
                r.clock = sensor(log, 1, 10000);
                r.memoryClock = sensor(log, 2, 10000);
                r.temperature = sensor(log, 8, 150);
                r.fanRpm = sensor(log, 14, 30000);
                r.busy = sensor(log, 19, 100);
                r.memoryBusy = sensor(log, 20, 100);
                r.asicPower = sensor(log, 23, 3000);
                r.hotspot = sensor(log, 27, 150);
                r.boardPower = sensor(log, 73, 3000);
            }
        }
        // Overdrive 5 works on legacy TeraScale drivers, including ADL1.
        Activity a{}; a.size = sizeof(a);
        int status = -1;
        if (context) {
            const auto query = get<int (*)(Context, int, Activity *)>("ADL2_Overdrive5_CurrentActivity_Get");
            if (query) status = query(context, index, &a);
        } else if (legacy) {
            const auto query = get<int (*)(int, Activity *)>("ADL_Overdrive5_CurrentActivity_Get");
            if (query) status = query(index, &a);
        }
        if (status == 0) {
            if (r.clock < 0 && a.engineClock > 0) r.clock = a.engineClock / 100.0;
            if (r.memoryClock < 0 && a.memoryClock > 0) r.memoryClock = a.memoryClock / 100.0;
            if (r.busy < 0 && a.busy >= 0 && a.busy <= 100) r.busy = a.busy;
        }
        if (r.temperature < 0) {
            Temperature t{}; t.size = sizeof(t);
            status = -1;
            if (context) {
                const auto query = get<int (*)(Context, int, int, Temperature *)>("ADL2_Overdrive5_Temperature_Get");
                if (query) status = query(context, index, 0, &t);
            } else if (legacy) {
                const auto query = get<int (*)(int, int, Temperature *)>("ADL_Overdrive5_Temperature_Get");
                if (query) status = query(index, 0, &t);
            }
            if (status == 0 && t.milliC > 0 && t.milliC < 150000) r.temperature = t.milliC / 1000.0;
        }
        if (r.fanRpm < 0) {
            Fan f{}; f.size = sizeof(f); f.speedType = 2; // RPM
            status = -1;
            if (context) {
                const auto query = get<int (*)(Context, int, int, Fan *)>("ADL2_Overdrive5_FanSpeed_Get");
                if (query) status = query(context, index, 0, &f);
            } else if (legacy) {
                const auto query = get<int (*)(int, int, Fan *)>("ADL_Overdrive5_FanSpeed_Get");
                if (query) status = query(index, 0, &f);
            }
            if (status == 0 && f.speedType == 2 && f.speed >= 0 && f.speed <= 30000) r.fanRpm = f.speed;
        }
        return r;
    }
};

AdlQuery::AdlQuery() = default;
AdlQuery::~AdlQuery() = default;
AdlReading AdlQuery::read(unsigned device, unsigned subsystem) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    std::map<std::tuple<int,int,int>, std::vector<int>> physical;
    for (const auto &a : impl_->adapters()) {
        if (!a.exists || a.index < 0 || a.bus < 0 || a.device < 0 || a.function < 0) continue;
        const auto pnp = gpu::lower(bounded(a.pnp) + " " + bounded(a.udid));
        if (hexField(pnp, "ven_", 4) != 0x1002 ||
            hexField(pnp, "dev_", 4) != static_cast<int>(device)) continue;
        const int sub = hexField(pnp, "subsys_", 8);
        if (subsystem && static_cast<unsigned>(sub) != subsystem) continue;
        physical[{a.bus,a.device,a.function}].push_back(a.index);
    }
    // Reject ambiguous matches rather than attribute one AMD card's sensors to another.
    if (physical.size() != 1) return {};
    for (int index : physical.begin()->second) {
        auto r = impl_->sample(index);
        if (r.available()) return r;
    }
    return {};
}
} // namespace gtop::win
