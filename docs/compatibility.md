# Hardware compatibility

[Home](../README.md) · [Português (Brasil)](pt-BR/compatibility.md)

The matrix describes implemented paths, not universal driver support or physical validation.

| Family | Windows | Linux | macOS |
| --- | --- | --- | --- |
| Intel Gen6 | DXGI/PDH, optional legacy WDDM | i915, sysfs/debugfs, PMU when exposed | Compatible Intel Macs/releases |
| Intel Xe-LP | PDH, Level Zero | i915/xe | No general native support guarantee |
| NVIDIA Ampere/Blackwell | NVML, DXGI/PDH | NVIDIA SMI, DRM | No modern native driver |
| AMD TeraScale2 | ADL Overdrive 5, WDDM | radeon, hwmon/debugfs | Compatible Intel Macs/releases |
| AMD RDNA2 | ADL PMLog, WDDM | amdgpu, hwmon/fdinfo | Apple-supported models only |
| Apple G16 | No native path | No dedicated G16 collector | AGX/IOReport/SMC/CLPC |
| VideoCore | No native path | V3D/DRM | No native path |
| Jetson | No native path | nvgpu/devfreq | No native path |

Adreno is outside the targeted architecture extension. Unknown devices are not assigned invented generations.

## HD Graphics 3000

Gen6 GT2 PCI IDs: 8086:0112, 0122, 0116, 0126. HD 2000 belongs to Gen6 but is not identified as HD 3000 by those IDs. Level Zero is not supported on Sandy Bridge. Shared system memory, graphics aperture and dedicated memory are different metrics.

## OpenCL inventory

Optional dynamic runtime discovery at startup enumerates GPUs without creating contexts or launching kernels. Static compute units, global memory, maximum clock and API version are not live activity or occupied VRAM. Association is conservative; OpenCL presence does not prove ONNX Runtime EP compatibility.

See [Windows](platforms/windows.md), [Linux](platforms/linux.md) and [macOS](platforms/macos.md).
