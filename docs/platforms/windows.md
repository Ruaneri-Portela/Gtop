# Windows collectors

[Home](../../README.md) · [Português (Brasil)](../pt-BR/platforms/windows.md)

## Collection paths

- DXGI enumerates hardware adapters and identifies them by LUID.
- PDH provides GPU Engine, GPU Adapter Memory and GPU Process Memory counters, when the WDDM driver exposes them.
- Optional D3DKMT queries provide global node runtime and resident local/aperture memory. Compatible newer WDDM interfaces may expose node clocks, memory frequency, temperature and fan RPM. CMake probes SDK declarations before enabling these paths.
- NVIDIA NVML dynamically loads nvml.dll: utilization, memory, graphics/memory clocks and maxima, temperature, power/limit, fan and PCIe link, encoder/decoder.
- AMD ADL uses read-only Overdrive 5 for older Radeon models and PMLog on newer devices. Association is conservative when identical adapters cannot be distinguished.
- Intel Level Zero Sysman uses ze_loader.dll for frequency domains, temperature and energy-derived power when supported. Sandy Bridge is excluded.

## Memory and limitations

Dedicated and shared memory are independent. Aperture resident memory is not dedicated VRAM. Vendor readings supplement OS counters; missing or ambiguous readings stay unavailable. Legacy WDDM support does not guarantee clock/temperature access on HD 3000. No hardware driver is installed by Gtop.

Relevant source: windows/gpu.cpp, legacy_stats.cpp, nvml.cpp, adl.cpp, levelzero.cpp.

See [build instructions](../build.md) and [telemetry](../telemetry.md).
