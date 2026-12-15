#define NOMINMAX
#include "legacy_stats.hpp"
#include <algorithm>
#ifdef GTOP_HAS_D3DKMT
#include <d3dkmthk.h>
#endif

namespace gtop::win {
LegacyReading LegacyStats::sample(LUID luid, const std::wstring &key) {
    LegacyReading out;
#ifdef GTOP_HAS_D3DKMT
    // WDDM global node/segment statistics predate the GPU PDH counter sets.
    // Use SDK declarations, never undocumented guessed offsets.
    using Query = NTSTATUS (APIENTRY *)(const D3DKMT_QUERYSTATISTICS *);
    static const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTQueryStatistics"));
    if (!query) return out;
    D3DKMT_QUERYSTATISTICS adapter{};
    adapter.Type = D3DKMT_QUERYSTATISTICS_ADAPTER; adapter.AdapterLuid = luid;
    if (query(&adapter) < 0) return out;
    const auto nodes = adapter.QueryResult.AdapterInformation.NodeCount;
    const auto segments = adapter.QueryResult.AdapterInformation.NbSegments;
    const auto now = std::chrono::steady_clock::now();
    if (nodes <= 128) for (unsigned i = 0; i < nodes; ++i) {
        D3DKMT_QUERYSTATISTICS q{};
        q.Type = D3DKMT_QUERYSTATISTICS_NODE; q.AdapterLuid = luid; q.QueryNode.NodeId = i;
        if (query(&q) < 0) { previous_.erase({key,i}); continue; }
        const auto ticks = q.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart;
        if (ticks < 0) continue;
        auto old = previous_.find({key,i});
        if (old != previous_.end() && static_cast<uint64_t>(ticks) >= old->second.ticks) {
            const double seconds = std::chrono::duration<double>(now - old->second.time).count();
            if (seconds > 0) {
                const double busy = (ticks - old->second.ticks) / (seconds * 100000.0);
                if (busy <= 105.0) {
                    out.engines[i] = std::clamp(busy, 0.0, 100.0);
                    out.busy = std::max(out.busy, out.engines[i]);
                }
            }
        }
        previous_[{key,i}] = {static_cast<uint64_t>(ticks), now};
    }
    if (segments > 0 && segments <= 128) {
        double local = 0, aperture = 0;
        bool complete = true, hasLocal = false, hasAperture = false;
        for (unsigned i = 0; i < segments; ++i) {
            D3DKMT_QUERYSTATISTICS q{};
            q.Type = D3DKMT_QUERYSTATISTICS_SEGMENT; q.AdapterLuid = luid; q.QuerySegment.SegmentId = i;
            if (query(&q) < 0) { complete = false; break; }
            const auto &s = q.QueryResult.SegmentInformation;
            const double mib = static_cast<double>(s.BytesResident) / 1048576.0;
            if (s.Aperture) { aperture += mib; hasAperture = true; }
            else { local += mib; hasLocal = true; }
        }
        if (complete && hasLocal) out.dedicatedMiB = local;
        if (complete && hasAperture) out.apertureMiB = aperture;
    }
#ifdef GTOP_HAS_D3DKMT_PERFDATA
    // WDDM 2.4+ performance data: supplement vendor APIs, never assume
    // that a legacy driver implements these newer queries.
    using Open = NTSTATUS (APIENTRY *)(D3DKMT_OPENADAPTERFROMLUID *);
    using Close = NTSTATUS (APIENTRY *)(const D3DKMT_CLOSEADAPTER *);
    using Info = NTSTATUS (APIENTRY *)(const D3DKMT_QUERYADAPTERINFO *);
    const auto gdi = GetModuleHandleW(L"gdi32.dll");
    static const auto openAdapter = reinterpret_cast<Open>(GetProcAddress(gdi, "D3DKMTOpenAdapterFromLuid"));
    static const auto closeAdapter = reinterpret_cast<Close>(GetProcAddress(gdi, "D3DKMTCloseAdapter"));
    static const auto adapterInfo = reinterpret_cast<Info>(GetProcAddress(gdi, "D3DKMTQueryAdapterInfo"));
    D3DKMT_OPENADAPTERFROMLUID opened{}; opened.AdapterLuid = luid;
    if (openAdapter && closeAdapter && adapterInfo && openAdapter(&opened) >= 0) {
        D3DKMT_QUERYADAPTERINFO info{};
        info.hAdapter = opened.hAdapter;
        D3DKMT_ADAPTER_PERFDATA perf{};
        info.Type = KMTQAITYPE_ADAPTERPERFDATA;
        info.pPrivateDriverData = &perf;
        info.PrivateDriverDataSize = sizeof(perf);
        if (adapterInfo(&info) >= 0) {
            if (perf.Temperature > 0 && perf.Temperature <= 1500) out.temperature = perf.Temperature / 10.0;
            if (perf.FanRPM > 0 && perf.FanRPM < 30000) out.fanRpm = perf.FanRPM;
            if (perf.MemoryFrequency > 0) out.memoryClock = perf.MemoryFrequency / 1e6;
            if (perf.MaxMemoryFrequency > 0) out.maxMemoryClock = perf.MaxMemoryFrequency / 1e6;
        }
        if (nodes <= 128) for (unsigned i = 0; i < nodes; ++i) {
            D3DKMT_NODE_PERFDATA data{}; data.NodeOrdinal = i;
            info.Type = KMTQAITYPE_NODEPERFDATA;
            info.pPrivateDriverData = &data; info.PrivateDriverDataSize = sizeof(data);
            if (adapterInfo(&info) >= 0 && (data.Frequency > 0 || data.MaxFrequency > 0))
                out.nodeClocks[i] = {data.Frequency / 1e6, data.MaxFrequency / 1e6};
        }
        D3DKMT_CLOSEADAPTER closed{}; closed.hAdapter = opened.hAdapter;
        closeAdapter(&closed);
    }
#endif
#else
    (void)luid; (void)key;
#endif
    return out;
}
}
