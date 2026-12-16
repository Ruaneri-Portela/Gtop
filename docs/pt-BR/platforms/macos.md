# Coletores macOS

[Início](../../../README.pt-BR.md) · [English](../../platforms/macos.md)

## Descoberta e leituras da GPU

IOKit/IOAccelerator descobre GPUs e lê PerformanceStatistics: utilização de dispositivo, renderizador e tiler; alocações de memória do sistema; divisões/recuperações de cenas e estatísticas PB quando expostas. Drivers de Macs Intel podem expor clocks, temperaturas, VRAM e GART. Sensores específicos da Apple não são atribuídos a GPUs Intel/AMD.

No Apple Silicon, a residência em estados de desempenho IOReport (GPUPH) é combinada com a tabela DVFS do pmgr (voltage-states9) para frequência/tensão ponderadas e utilização. Contadores AGX GPU Energy usam conversão energia/tempo. Estados ausentes ou desconhecidos não devem ser tratados como leituras válidas.

## Fontes de energia e temperatura

CLPC expõe acumuladores de energia em SoCs suportados, incluindo CPU, GPU, ANE, DRAM, DCS e pacote. No macOS 27, atualizações do PMGR Energy Model podem depender da entitlement privada com.apple.private.pmgr.nrg.reporting; CLPC é alternativa quando disponível. A tabela de chaves foi adaptada do macpow/macmon.

SMC lê chaves GPU (Tg*), ANE (Ta*), CPU (Tp*/Te*), SoC e ventoinhas (FNum/F<n>Ac). IOHID é fallback de temperatura da GPU, incluindo nomes PMU TP*g. Notas anteriores da implementação relatam canais IOReport de temperatura zerados no M4 Pro/macOS 27; por isso as fontes alternativas são importantes.

Memória unificada usa hw.memsize e host_statistics64. É RAM do sistema, não memória dedicada da GPU. Potência e temperatura do Neural Engine aparecem como métricas do sistema quando disponíveis; potência não é utilização.

## Processos e limitações

Contextos IOGPU são agrupados por PID. A atividade é estimada por deltas de tempo comparáveis e utilização medida do dispositivo. Mudanças no conjunto de clientes podem invalidar uma amostra. Processos somente API são descobertos por varredura em cache de bibliotecas mapeadas e não devem ser atribuídos arbitrariamente a múltiplas GPUs. Alocação GPU não é inferida do RSS da CPU. Engines inferidas pela API são indícios, não atividade medida por engine.

Interfaces privadas podem mudar entre versões; chaves CLPC não suportadas e sensores inacessíveis permanecem indisponíveis. Não desative a segurança do sistema.

Código relevante: apple/display.cpp, gpu.cpp, iokit.cpp, clpc.cpp, clpc_keys.hpp, smc.cpp, npu.cpp, process_scan.cpp.

Veja [telemetria](../telemetry.md) e [créditos de terceiros](../../../THIRD_PARTY_NOTICES.pt-BR.md).
