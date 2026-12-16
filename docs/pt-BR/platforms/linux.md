# Coletores Linux

[Início](../../../README.pt-BR.md) · [English](../../platforms/linux.md)

## Caminho DRM comum

O provedor enumera /sys/class/drm, lê a identidade do driver e preserva domínios PCI. Processos são contabilizados por /proc/PID/fdinfo e clientes DRM são deduplicados entre FDs herdados/duplicados. Deltas de tempo/ciclos por engine são normalizados pela capacidade quando disponível. Mapas de bibliotecas fornecem indícios de APIs. hwmon fornece temperatura, potência, energia e ventoinha quando expostos.

## Intel

Caminhos sysfs i915 e xe expõem clocks atuais/máximos. Limites RPn/RP0/RP1 e boost, residência RC6 e alocações GEM fornecem detalhes adicionais. O fallback debugfs opcional lê frequências e GEM legados. Eventos PMU i915 usam perf_event_open com permissões e hardware compatível, sem acesso direto MMIO. Gen6/HD 3000 depende de caminhos legados, não de Level Zero.

## AMD

AMDGPU lê estados DPM ativos para clocks gráficos e da memória, limites, VRAM/GTT, atividade da memória, temperaturas junction/memória e tensão quando disponíveis. Drivers Radeon antigos podem expor radeon_pm_info em debugfs legível. GTT não é VRAM física.

## NVIDIA

NVIDIA SMI fornece utilização GPU/memória, ocupação, temperatura, clocks e máximos, potência/limites, ventoinha, PCIe, encoder/decoder e processos quando suportado. A associação PCI preserva o domínio. Chamadas de utilitários externos possuem timeout. Inventário Vulkan complementa a descoberta, não a telemetria em tempo real.

## Embarcados

V3D expõe filas VideoCore, estatísticas GPU e clientes DRM quando suportado. Jetson usa carga e frequência nvgpu/devfreq. Temperaturas de dispositivo e SoC são conceitos separados. O repositório inclui fixtures Raspberry Pi e Jetson; o README anterior relatava smoke tests no Raspberry Pi 4/5, não validação de todos os coletores atuais.

Código relevante: linux/gpu.cpp, intel.cpp, nvidia.cpp, vulkan.cpp, embedded.cpp, raspberry.cpp.

Veja [telemetria](../telemetry.md) e [compilação](../build.md).
