# Coletores Windows

[Início](../../../README.pt-BR.md) · [English](../../platforms/windows.md)

## Caminhos de coleta

- DXGI enumera adaptadores e os identifica por LUID.
- PDH fornece contadores GPU Engine, GPU Adapter Memory e GPU Process Memory quando o WDDM os expõe.
- Consultas D3DKMT opcionais fornecem tempo de execução global por nó e memória residente local/aperture. Interfaces WDDM recentes compatíveis podem expor clocks por nó, frequência da memória, temperatura e RPM. O CMake verifica declarações do SDK antes de habilitá-las.
- NVIDIA NVML carrega nvml.dll dinamicamente: utilização, memória, clocks gráficos/de memória e máximos, temperatura, potência/limite, ventoinha, PCIe, encoder/decoder.
- AMD ADL usa Overdrive 5 somente leitura em Radeon antigas e PMLog em dispositivos recentes. A associação é conservadora quando placas idênticas não podem ser diferenciadas.
- Intel Level Zero Sysman usa ze_loader.dll para domínios de frequência, temperatura e potência derivada da energia quando suportado. Sandy Bridge é excluída.

## Memória e limitações

Memória dedicada e compartilhada são independentes. Memória residente da aperture não é VRAM dedicada. Leituras dos fabricantes complementam contadores do sistema; métricas ausentes ou ambíguas permanecem indisponíveis. WDDM legado não garante clock/temperatura na HD 3000. O Gtop não instala drivers.

Código relevante: windows/gpu.cpp, legacy_stats.cpp, nvml.cpp, adl.cpp, levelzero.cpp.

Veja [compilação](../build.md) e [telemetria](../telemetry.md).
