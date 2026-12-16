# Gtop

**English** | [Português (Brasil)](README.pt-BR.md)

A native GPU monitor for Windows, Linux and macOS, written in C++17. Gtop combines operating-system counters with vendor telemetry in a responsive terminal interface.

## Features

- Per-adapter utilization, graphics and memory clocks, temperature, power, fan and memory readings when available.
- Hardware engine activity, process lists and driver-specific tables.
- Multi-GPU navigation, utilization history, persistent process selection and pause/resume.
- Responsive UTF-8 interface, ASCII fallback, optional ANSI colors and English/Portuguese UI.
- One-shot snapshots and repeatable logging.
- Optional OpenCL inventory without a mandatory vendor SDK.

Unavailable readings are not replaced with invented values. Hardware, driver, permissions and operating-system versions determine metric availability.

## Quick start

Install CMake 3.16+ and a C++17 compiler. Use Visual Studio and Windows SDK on Windows, GCC or Clang on Linux, and Xcode Command Line Tools on macOS.

```sh
git clone https://github.com/Ruaneri-Portela/Gtop.git
cd Gtop
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Linux and macOS:

```sh
./build/Gtop
./build/Gtop --once
./build/Gtop --interval 500ms
```

Windows (Visual Studio generator):

```powershell
.\build\Release\Gtop.exe
.\build\Release\Gtop.exe --once
```

## GPU families

| Architecture | Main telemetry paths |
| --- | --- |
| Intel Gen6 / Sandy Bridge (HD 3000) | i915, WDDM, IOAccelerator |
| Intel Xe-LP (Iris Xe) | i915/xe, Level Zero, PDH |
| NVIDIA Ampere / Blackwell | NVIDIA SMI, NVML, DRM, WDDM |
| AMD TeraScale2 / VLIW5 | Radeon, hwmon, ADL Overdrive 5 |
| AMD RDNA2 | AMDGPU, hwmon, ADL PMLog |
| Apple G16 | IOKit, IOReport, SMC, CLPC |
| Broadcom VideoCore | V3D/DRM |
| NVIDIA Jetson | nvgpu/devfreq |

This lists implemented paths, not a completed physical-hardware test matrix. See [hardware compatibility](docs/compatibility.md).

## Controls

| Key | Action |
| --- | --- |
| Q / Ctrl+C | Quit |
| Up / Down | Previous / next process |
| Page Up / Page Down | Jump 10 processes |
| Home / End | First / last process |
| Tab / Shift+Tab, Left / Right | Switch GPU |
| Enter / Esc | Select / deselect process |
| R | Refresh |
| + / - | Faster / slower refresh |
| P / Space | Pause / resume |
| H / ? | Toggle help |

## Documentation

| Guide | English | Português |
| --- | --- | --- |
| Build and test | [Build](docs/build.md) | [Compilação](docs/pt-BR/build.md) |
| Usage and CLI | [Usage](docs/usage.md) | [Uso](docs/pt-BR/usage.md) |
| Hardware coverage | [Compatibility](docs/compatibility.md) | [Compatibilidade](docs/pt-BR/compatibility.md) |
| Metrics and sampling | [Telemetry](docs/telemetry.md) | [Telemetria](docs/pt-BR/telemetry.md) |
| Windows | [Collectors](docs/platforms/windows.md) | [Coletores](docs/pt-BR/platforms/windows.md) |
| Linux | [Collectors](docs/platforms/linux.md) | [Coletores](docs/pt-BR/platforms/linux.md) |
| macOS | [Collectors](docs/platforms/macos.md) | [Coletores](docs/pt-BR/platforms/macos.md) |
| Source and contribution | [Development](docs/development.md) | [Desenvolvimento](docs/pt-BR/development.md) |

## License

Source headers identify the license as [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0). See [third-party notices](THIRD_PARTY_NOTICES.md).

Copyright 2026 Ruaneri Portela.
