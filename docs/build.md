# Build and test

[Home](../README.md) · [Português (Brasil)](pt-BR/build.md)

## Requirements

CMake 3.16+, C++17 and a native compiler toolchain. Linux requires standard userspace headers; Windows requires the Windows SDK; macOS links IOKit and CoreFoundation. Vendor SDKs and OpenCL development packages are optional.

### Linux

```sh
sudo apt install build-essential cmake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Gtop
```

The package command is for Debian-based systems, including Raspberry Pi OS. NVIDIA SMI and vulkaninfo are optional runtime utilities provided by drivers/distributions.

### Windows

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel
.\build\Release\Gtop.exe
```

Use a Visual Studio Developer shell. For Ninja or another single-configuration generator, set CMAKE_BUILD_TYPE=Release and run build/Gtop.exe. CMake probes D3DKMT declarations; unsupported SDK/WDK interfaces disable only their optional collector paths.

### macOS

```sh
xcode-select --install
# Install CMake separately if necessary.
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Gtop
```

Private telemetry may change across releases. Do not disable OS security protections to populate optional metrics.

## Tests

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

| Test | Coverage |
| --- | --- |
| GpuArchitecture | Architecture identification and inventory matching |
| TuiText | UTF-8 width, truncation and meters |
| RendererLayout | Layout and selection |
| I18n | Language parsing and catalog |
| Energy | Energy/power conversion |
| ClpcKeys | CLPC mappings |
| SmcValue | SMC decoding |
| Api | API normalization |
| LinuxGpuFixtures | Simulated DRM, V3D, Jetson, AMD and HD 3000 telemetry |

The Linux fixture runs without GPU hardware. Test availability is not evidence of a passing build. Verify idle/load readings, multiple adapters, process exits and unavailable sensors on physical devices. Include OS, driver, GPU model and exact command when reporting results.
