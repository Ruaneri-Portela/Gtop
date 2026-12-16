# Telemetry reference

[Home](../README.md) · [Português (Brasil)](pt-BR/telemetry.md)

| Metric | Interpretation |
| --- | --- |
| GPU utilization | Native activity; engine peak and observed client activity are distinct fallbacks |
| Engine utilization | Busy time or cycles divided by time/capacity |
| Graphics clock | Actual, sampled or residency-weighted frequency |
| Maximum clock | Driver limit or static capability, not sustained performance |
| Memory clock | Memory-domain frequency, not effective transfer rate |
| Temperature | Core, hotspot or memory sensor; not interchangeable |
| Power | Watts measured directly or derived from energy/time |
| Voltage | Driver reading with source-specific conversion |
| Fan | RPM, duty cycle or vendor percentage |
| Dedicated/shared memory | Driver-reported capacity or occupancy |
| GART/aperture | Address mapping or aperture statistics, not physical VRAM |
| GEM | Graphics allocation totals, not necessarily resident memory |
| Memory activity | Controller activity, not occupied capacity |
| RC6 | Low-power residency, not inverse GPU busy |
| PCIe | Negotiated generation and width where exposed |
| OpenCL | Static capabilities, not live metrics |

Memory uses MiB/GiB, clocks MHz, temperature Celsius and power watts.

## Sampling and attribution

A first sample, counter reset or denied sensor may yield N/A. An unavailable counter is not zero. GPU history must not substitute memory occupancy for GPU activity.

DRM deltas are calculated by client before PID aggregation; aliases are deduplicated and resident/allocated counters are not blindly summed. Shared buffers can appear in more than one process, so per-process sums are not device occupancy. Process runtime detection is inferred from loaded libraries and does not prove submission. Inferred engine names describe possible use, not measured activity.

macOS process activity is an estimated share of device activity from comparable client deltas. CPU RSS is not GPU memory. System-wide unified RAM usage is not dedicated GPU memory. ANE power is not ANE utilization.

Prefer native sensors, then clearly labeled fallbacks. Never fabricate sensor values or combine readings from ambiguous adapters.
