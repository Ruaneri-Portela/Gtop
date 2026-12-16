# Developer guide

[Home](../README.md) · [Português (Brasil)](pt-BR/development.md)

## Source layout

| Directory | Responsibility |
| --- | --- |
| app/ | CLI, sampling loop and application state |
| core/ | Sample model, provider interface, formatting, architecture identification, OpenCL inventory and i18n |
| tui/ | Terminal, UTF-8, theme, renderer and layout |
| windows/ | DXGI/PDH/WDDM and vendor APIs |
| linux/ | DRM/sysfs/proc and vendor/embedded collectors |
| apple/ | IOKit, IOReport, IOHID, SMC, CLPC, NPU |
| tests/ | Unit tests and simulated Linux fixtures |

Platform collectors implement GpuProvider::sample() (core/provider.hpp) and return Sample, GpuInfo, Metric, ProcessRow and Table objects from core/model.hpp. They do not print UI. The renderer does not depend on driver APIs.

## Collector checklist

1. Discover adapters with stable native identity and match telemetry unambiguously.
2. Use read-only interfaces and prefer native measurements.
3. Convert units explicitly; validate finite values, counter resets and sample intervals.
4. Separate capacity, allocation, residency and activity.
5. Keep unavailable metrics distinct from zero. Avoid stale values and invented hardware support.
6. Bound external calls; close handles and resources. Keep optional libraries optional.
7. Add deterministic fixtures for parsing, multiple adapters, missing values and counter changes.

The i18n catalog is indexed by core/i18n.hpp and implemented in core/i18n.cpp. Update English and Brazilian Portuguese entries together for shared UI strings; some driver-specific labels remain English.

## Documentation and testing

English is canonical. Update the matching Portuguese guide when behavior changes. Keep compatibility claims conditional and separate implementation from validation. Run [CTest](build.md) and verify physical sensors before claiming complete hardware support. Preserve attribution in [third-party notices](../THIRD_PARTY_NOTICES.md).
