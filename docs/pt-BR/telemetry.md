# Referência de telemetria

[Início](../../README.pt-BR.md) · [English](../telemetry.md)

| Métrica | Interpretação |
| --- | --- |
| Utilização GPU | Atividade nativa; pico de engine e atividade dos clientes observados são alternativas distintas |
| Utilização por engine | Tempo ocupado ou ciclos divididos por tempo/capacidade |
| Clock gráfico | Frequência efetiva, amostrada ou ponderada por residência |
| Clock máximo | Limite do driver ou capacidade estática, não desempenho sustentado |
| Clock da memória | Frequência do domínio de memória, não taxa efetiva |
| Temperatura | Sensor do núcleo, hotspot ou memória; não intercambiáveis |
| Potência | Watts medidos ou derivados de energia/tempo |
| Tensão | Leitura do driver com conversão específica da fonte |
| Ventoinha | RPM, duty cycle ou percentual do fabricante |
| Memória dedicada/compartilhada | Capacidade ou ocupação informada pelo driver |
| GART/aperture | Mapeamento de endereços ou aperture, não VRAM física |
| GEM | Alocações gráficas, não necessariamente residentes |
| Atividade da memória | Atividade do controlador, não ocupação |
| RC6 | Residência em baixo consumo, não inverso da utilização |
| PCIe | Geração e largura negociadas quando expostas |
| OpenCL | Capacidades estáticas, não métricas em tempo real |

Memória usa MiB/GiB, clocks MHz, temperatura Celsius e potência watts.

## Amostragem e atribuição

A primeira amostra, reinício do contador ou acesso negado pode resultar em N/A. Contador indisponível não é zero. O histórico não deve substituir atividade da GPU pela ocupação de memória.

Os deltas DRM são calculados por cliente antes do agrupamento por PID; aliases são deduplicados e contadores residentes/alocados não são somados indiscriminadamente. Buffers compartilhados podem aparecer em mais de um processo, portanto a soma por processo não equivale à ocupação do dispositivo. A API por processo é inferida das bibliotecas carregadas, sem provar submissão. Engines inferidas indicam uso possível, não atividade medida.

A atividade por processo no macOS é uma estimativa da parcela da atividade do dispositivo a partir de deltas comparáveis. RSS da CPU não é memória da GPU. O uso da RAM unificada do sistema não é memória dedicada da GPU. Potência do ANE não é utilização do ANE.

Priorize sensores nativos e alternativas claramente rotuladas. Nunca invente valores ou misture leituras de adaptadores ambíguos.
