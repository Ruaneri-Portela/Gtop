# Compatibilidade de hardware

[Início](../../README.pt-BR.md) · [English](../compatibility.md)

A matriz descreve caminhos implementados, não suporte universal de drivers ou validação física.

| Família | Windows | Linux | macOS |
| --- | --- | --- | --- |
| Intel Gen6 | DXGI/PDH, WDDM legado opcional | i915, sysfs/debugfs, PMU quando exposto | Macs Intel/versões compatíveis |
| Intel Xe-LP | PDH, Level Zero | i915/xe | Sem garantia de suporte nativo geral |
| NVIDIA Ampere/Blackwell | NVML, DXGI/PDH | NVIDIA SMI, DRM | Sem driver nativo moderno |
| AMD TeraScale2 | ADL Overdrive 5, WDDM | radeon, hwmon/debugfs | Macs Intel/versões compatíveis |
| AMD RDNA2 | ADL PMLog, WDDM | amdgpu, hwmon/fdinfo | Apenas modelos suportados pela Apple |
| Apple G16 | Sem caminho nativo | Sem coletor G16 dedicado | AGX/IOReport/SMC/CLPC |
| VideoCore | Sem caminho nativo | V3D/DRM | Sem caminho nativo |
| Jetson | Sem caminho nativo | nvgpu/devfreq | Sem caminho nativo |

Adreno está fora da extensão de arquiteturas. Dispositivos desconhecidos não recebem gerações inventadas.

## HD Graphics 3000

IDs PCI Gen6 GT2: 8086:0112, 0122, 0116, 0126. HD 2000 pertence à Gen6, mas não é identificada como HD 3000 por esses IDs. Sandy Bridge não suporta Level Zero. Memória compartilhada, aperture gráfica e memória dedicada são métricas diferentes.

## Inventário OpenCL

A descoberta opcional carrega o runtime dinamicamente na inicialização e enumera GPUs sem criar contextos ou executar kernels. Unidades de computação, memória global, clock máximo e versão da API são capacidades estáticas, não atividade ou VRAM ocupada. A associação é conservadora; a presença de OpenCL não comprova compatibilidade com o EP do ONNX Runtime.

Veja [Windows](platforms/windows.md), [Linux](platforms/linux.md) e [macOS](platforms/macos.md).
