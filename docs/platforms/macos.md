# macOS collectors

[Home](../../README.md) · [Português (Brasil)](../pt-BR/platforms/macos.md)

## Discovery and GPU readings

IOKit/IOAccelerator discovers GPUs and reads PerformanceStatistics: device, renderer and tiler utilization; system-memory allocations; scene splits/recoveries and PB statistics when exposed. Intel Mac drivers may expose clocks, temperatures, VRAM and GART counters. Apple-specific sensors are not attributed to Intel/AMD GPUs.

On Apple Silicon, IOReport GPU performance-state residency (GPUPH) combines with the pmgr DVFS table (voltage-states9) for weighted frequency/voltage and utilization. AGX GPU Energy counters use energy/time conversion. Missing or unknown states must not be treated as valid readings.

## Energy and thermal sources

CLPC exposes energy accumulators on supported SoCs, including CPU, GPU, ANE, DRAM, DCS and package. On macOS 27, PMGR Energy Model updates may be restricted by the private com.apple.private.pmgr.nrg.reporting entitlement; CLPC is an alternative where available. The key table is adapted from macpow/macmon.

SMC reads GPU (Tg*), ANE (Ta*), CPU (Tp*/Te*), SoC and fan keys (FNum/F<n>Ac). IOHID is a fallback for GPU temperature, including PMU TP*g names. The previous implementation notes report zeroed IOReport temperature channels on M4 Pro/macOS 27; this is why alternate sources matter.

Unified memory uses hw.memsize and host_statistics64. It is system RAM, not dedicated GPU memory. Neural Engine power and temperature appear as system metrics when available; power is not utilization.

## Process accounting and limitations

IOGPU client contexts are grouped by PID. Activity is estimated from comparable time deltas and measured device utilization. Changes in client sets can invalidate a sample. API-only processes are discovered from cached mapped-library scans and must not be assigned arbitrarily to multiple GPUs. GPU allocation is not inferred from CPU RSS. Engine labels inferred from API are hints, not measured per-engine activity.

Private interfaces can change with OS releases; unsupported CLPC keys and inaccessible sensors remain unavailable. Do not disable system security.

Relevant source: apple/display.cpp, gpu.cpp, iokit.cpp, clpc.cpp, clpc_keys.hpp, smc.cpp, npu.cpp, process_scan.cpp.

See [telemetry](../telemetry.md) and [third-party notices](../../THIRD_PARTY_NOTICES.md).
