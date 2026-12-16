# Linux collectors

[Home](../../README.md) · [Português (Brasil)](../pt-BR/platforms/linux.md)

## Common DRM path

The provider enumerates /sys/class/drm, reads driver identity and preserves PCI domains. Process accounting uses /proc/PID/fdinfo and deduplicates DRM clients across inherited/duplicated FDs. Engine time/cycle deltas are normalized by capacity where available. Library maps provide API hints. hwmon provides temperature, power, energy counters and fan readings where exported.

## Intel

i915 and xe sysfs paths expose current/maximum clocks. RPn/RP0/RP1 and boost limits, RC6 residency and GEM allocations provide additional detail. Optional debugfs fallback reads legacy frequency and GEM information. i915 PMU engine events use perf_event_open with permissions and supported hardware; no direct MMIO is required. Gen6/HD 3000 relies on legacy paths, not Level Zero.

## AMD

AMDGPU reads active DPM states for graphics and memory clocks, limits, VRAM/GTT, memory activity, junction/memory temperatures and voltage when available. Older Radeon drivers may expose radeon_pm_info via readable debugfs. Do not confuse GTT with physical VRAM.

## NVIDIA

NVIDIA SMI supplies GPU/memory utilization, memory occupancy, temperature, clocks and maxima, power/limits, fan, PCIe, encoder/decoder and process readings where supported. PCI association preserves the domain. External utility calls are bounded by timeout. Vulkan inventory complements discovery but is not a live telemetry source.

## Embedded

V3D exposes VideoCore queues, GPU statistics and DRM clients when supported. Jetson uses nvgpu/devfreq load and frequency. Device and SoC temperatures are separate concepts. The repository includes Raspberry Pi and Jetson fixtures; prior README reported Raspberry Pi 4/5 smoke tests, not validation of every current collector.

Relevant source: linux/gpu.cpp, intel.cpp, nvidia.cpp, vulkan.cpp, embedded.cpp, raspberry.cpp.

See [telemetry](../telemetry.md) and [build](../build.md).
