# Gtop — monitor de GPUs

Monitor de GPU para terminal em C++17, com TUI responsiva e coleta nativa em
Windows, Linux e macOS. A interface é centralizada em uma coluna de leitura,
adapta o layout à largura/altura do terminal e permite navegar entre GPUs e
processos.

## Arquiteturas do ONNX Runtime EP OpenCL

O Gtop identifica as famílias Xe-LP, Ampere, Blackwell, TeraScale2/VLIW5,
RDNA2 e Apple G16 pelo nome/IDs conhecidos. Adreno não faz parte desta extensão.
A identificação é conservadora: modelos desconhecidos não recebem uma geração
inventada. O inventário OpenCL é opcional e carregado dinamicamente uma vez no
início (sem SDK ou dependência obrigatória); `GTOP_DISABLE_OPENCL=1` desativa-o.
As capacidades estáticas CL (unidades, memória global, clock máximo e versão)
não são utilização, VRAM dedicada nem clock instantâneo. Dispositivos sem
coletor nativo podem ser listados pelo OpenCL quando a associação é inequívoca;
não são atribuídos processos ou porcentagens fictícias a esses dispositivos.

| Família | Windows | Linux | macOS |
|---|---|---|---|
| Gen6 / Sandy Bridge (HD 3000) | DXGI/PDH conforme WDDM legado | i915, sysfs, debugfs | IOAccelerator em Macs compatíveis |
| Xe-LP | DXGI/PDH, Level Zero se disponível | i915/xe, DRM/hwmon | apenas driver compatível |
| Ampere / Blackwell | DXGI/PDH, NVML | DRM, NVML/nvidia-smi | sem driver moderno nativo |
| TeraScale2 | DXGI/PDH quando WDDM suporta; ADL Overdrive 5 e OpenCL legado | radeon, hwmon, OpenCL legado | IOKit/OpenCL em Macs Intel e versões compatíveis |
| RDNA2 | DXGI/PDH e ADL PMLog | amdgpu, fdinfo/hwmon | modelos suportados pelo driver Apple em Macs Intel |
| G16 | sem driver nativo | apenas driver disponível | IOKit, AGX, IOReport/SMC/CLPC |

No Windows, ADL é carregada dinamicamente, sem SDK e somente para leitura.
Sensores são associados por identidade PCI inequívoca; placas idênticas sem
identificação suficiente mantêm apenas métricas DXGI/PDH.
Sem driver/contador exposto, métricas ficam indisponíveis.

Telemetria real: AMD Linux usa hwmon, estados DPM ativos, limites DPM,
atividade de memória e sensores de junction/memória quando publicados.
Radeon legado pode usar radeon_pm_info (debugfs somente leitura, se acessível).
Intel Linux consulta i915 e xe. Sandy Bridge/HD 3000 também consulta limites
RPn/RP0/RP1, boost, residência RC6 e alocações GEM no debugfs quando acessível.
RC6 não é utilização e GEM não é VRAM física. No macOS Intel, GART e memória
compartilhada são contadores distintos. HD 3000 não usa Level Zero. Em Linux, PMU i915 por engine é consultado
quando o kernel disponibiliza o evento e permite acesso; o pico dos engines
é apresentado como atividade global aproximada. No Windows, quando o header
D3DKMT do SDK/WDK está disponível na compilação, as estatísticas WDDM de
nós e segmentos complementam PDH; memória residente de aperture não é VRAM.
Com SDK e driver WDDM 2.4+ compatíveis, também consulta temperatura, RPM,
frequências da memória e clocks por nó quando as APIs do fabricante não os fornecem.
As sondagens de compilação desativam apenas os caminhos indisponíveis. NVML no Windows diferencia clocks atuais e
máximos e pode completar VRAM mesmo quando PDH informa apenas memória
compartilhada. No macOS Intel, os campos de VRAM, clocks e sensores do
IOAccelerator são condicionais ao driver; no Apple Silicon a RAM do sistema
não é memória dedicada da GPU. Valores desconhecidos não são tratados como 0. A presença de
OpenCL não comprova compatibilidade com o EP nem mede atividade de kernels.

## Recursos

- Painel por GPU com utilização, memória dedicada/compartilhada, engines,
  processos e tabelas específicas de cada driver.
- Coluna `API` padronizada entre os portes (Metal, Vulkan, OpenGL, OpenCL,
  Direct3D, CUDA, Level Zero...) e coluna `ENGINES` com as engines de hardware
  por processo (render, compute, 3D, enc, dec...). Quando o sistema não expõe o
  contador, as engines são derivadas da API (Metal → 3D,Compute; OpenCL →
  Compute; OpenGL → 3D), sem ficar `N/A`.
- Navegação: setas para percorrer processos, `Tab` para trocar de GPU e um card
  no topo com todos os dados do processo selecionado.
- Interface em inglês (EN_US) e português do Brasil (PT_BR), com detecção por
  ambiente e opção `--lang`.
- Bordas Unicode com fallback ASCII (`--ascii`), cores ANSI opcionais
  (`NO_COLOR`, `--no-color`, `--color`) e layout que se ajusta ao
  redimensionamento.
- Modos `--once` (uma amostra), `--frames N` e `--no-clear` para logging, com quadros completos.
- Barra de visão geral com adaptador ativo, intervalo/pausa, quantidade de processos e métricas do sistema quando couberem.
- Seleção persistente por PID quando os processos mudam de ordem; a GPU ativa aparece primeiro no painel interativo.
- Histórico de utilização distingue leituras indisponíveis de 0% e não utiliza VRAM como substituto de atividade da GPU.
- Windows: DXGI, contadores PDH de GPU Engine/Adapter Memory/Process Memory,
  NVML para NVIDIA e Level Zero Sysman para Intel.
- Linux: DRM em `/sys/class/drm`, `fdinfo` em `/proc`, hwmon (temperatura,
  potência, ventoinha), `nvidia-smi`, Vulkan, devfreq (Jetson) e filas VideoCore.
- macOS: IOKit/IOAccelerator, IOReport (frequência, potência, energia) e IOHID.

## Compilar e executar

No Linux/Raspberry Pi/Jetson, instale `cmake` e `g++`; no Windows, use CMake e
Visual Studio com Windows SDK; no macOS, use as Command Line Tools do Xcode.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/Gtop                 # Linux/macOS
.\build\Release\Gtop.exe      # Windows
```

Exemplos:

```sh
Gtop                         # TUI interativa
Gtop --once                  # uma amostra e sai
Gtop --frames 3              # três amostras (útil em CI)
Gtop --interval 500ms        # atualiza a cada 0,5 s
Gtop --lang pt_BR            # interface em português
Gtop --ascii --no-color      # terminal conservador
```

## Controles

| Tecla | Ação |
| --- | --- |
| `q`, `Ctrl+C` | Sair |
| `↑` / `↓` | Processo anterior / próximo (com rotação) |
| `PgUp` / `PgDn` | Pular 10 processos |
| `Home` / `End` | Primeiro / último processo |
| `Tab` / `Shift+Tab` | Próxima / GPU anterior |
| `←` / `→` | Também troca de GPU |
| `Enter` / `Esc` | Seleciona / desseleciona o processo |
| `r` | Forçar atualização |
| `+` / `-` | Intervalo mais rápido / mais lento |
| `p`, espaço | Pausar / retomar |
| `h`, `?` | Mostrar / esconder ajuda |

Em terminais largos a ajuda aparece como coluna lateral; em terminais estreitos
ela é exibida acima do conteúdo. Em terminais baixos, tabelas extras são
omitidas para preservar a lista de processos navegável.

## Idiomas

O catálogo fica em `core/i18n.cpp` e é indexado por um enum tipado
(`core/i18n.hpp`), então textos ausentes falham nos testes.

```sh
Gtop --lang en_US
Gtop --lang pt_BR
Gtop --lang auto            # usa GTOP_LANG, LC_ALL, LC_MESSAGES ou LANG
GTOP_LANG=pt_BR Gtop
```

Sem `--lang`, o padrão é a variável de ambiente (quando reconhecida) ou EN_US.
Os testes forçam EN_US para manter as fixtures determinísticas.

## Opções

```
--once              imprime uma amostra e sai
--frames <n>        sai após n amostras
--interval <valor>  intervalo de atualização (500ms, 2s, 1000)
--no-clear          acrescenta quadros em vez de redesenhar
--no-alt-screen     não usa a tela alternativa
--no-color          desativa cores ANSI
--color             força cores ANSI
--ascii             bordas e gráficos somente ASCII
--lang <código>     idioma: en_US, pt_BR ou auto
-h, --help          mostra a ajuda
-v, --version       mostra a versão
```

Percentuais por processo precisam de duas amostras; na primeira podem aparecer
como `N/A`.

## Arquitetura

```
app/       opções de linha de comando e laço de atualização
core/      modelo de dados, formatação de valores e catálogo i18n
tui/       terminal multiplataforma, layout/renderer, texto UTF-8 e tema
windows/   provedor DXGI + PDH, NVML e Level Zero Sysman
linux/     provedor DRM/sysfs/proc + módulos Intel, NVIDIA, Vulkan, Jetson, VideoCore
apple/     provedor IOKit/IOReport/IOHID
tests/     texto, layout responsivo, i18n e fixtures Linux
```

O contrato entre a TUI e os sistemas operacionais é `core/provider.hpp`: cada
plataforma implementa `GpuProvider::sample()` e devolve um `Sample` com GPUs,
métricas, processos e tabelas. O renderer não conhece nenhum driver; os módulos
de plataforma não imprimem nada.

## Plataformas

### Windows

`windows/gpu.cpp` enumera adaptadores de hardware via DXGI e combina:

- **PDH** (`GPU Engine`, `GPU Adapter Memory`, `GPU Process Memory`) para
  utilização por engine/processo e memória dedicada/compartilhada por adaptador
  e por processo. Os contadores são sincronizados a cada amostra, sem dormir
  dentro da coleta.
- **NVML** (`nvml.dll`, carregada dinamicamente) para NVIDIA: temperatura,
  potência e limite, clocks, utilização de memória, encoder e decoder.
- **Level Zero Sysman** (`ze_loader.dll`, carregada dinamicamente) para Intel:
  frequência, temperatura e potência quando o driver as expõe. No Linux o
  mesmo caminho Sysman existe, mas o Gtop não o usa no provedor Linux.

Quando um driver não expõe temperatura/potência (caso comum em iGPUs no
Windows), o painel mostra `N/A` e uma nota em vez de inventar valores. A VRAM
dedicada e a compartilhada são exibidas juntas; o medidor mais usado fica em
destaque e o outro em tom apagado.

### Linux / Intel / NVIDIA / Raspberry Pi

- `linux/gpu.cpp` enumera cada placa em `/sys/class/drm`, mostra driver, vendor
  e PCI, recolhe clientes e engines de `/proc/<pid>/fdinfo` e desenha um bloco
  independente por dispositivo. Clientes DRM são deduplicados por
  `drm-client-id` para não contar de novo FDs herdados por `fork()`/`dup()`.
- Memória dedicada (`mem_info_vram_*`) e compartilhada/GTT (`mem_info_gtt_*`)
  são exibidas juntas, com destaque para a mais usada. `hwmon` fornece
  temperatura, potência média/limite (ou energia por delta) e ventoinha.
- `linux/intel.cpp` complementa métricas Intel (GT busy, frequência,
  temperatura); `linux/nvidia.cpp` consulta `nvidia-smi` (utilização, memória,
  temperatura, clock, encoder/decoder e `pmon` por processo);
  `linux/vulkan.cpp` complementa a enumeração DRM via Vulkan (útil no WSL);
  `linux/embedded.cpp` cobre devfreq/nvgpu do Jetson e
  `linux/raspberry.cpp` exibe filas V3D e busy por engine.
- APIs por processo são inferidas pelos mapas de bibliotecas (Vulkan, OpenCL,
  OpenGL/EGL, CUDA, Level Zero, Direct3D via VKD3D/DXVK).

### Raspberry Pi / Jetson

- O DRM `v3d` é enumerado por dispositivo; as filas `gpu_stats` e o busy por
  engine aparecem em uma tabela própria. Processos/clientes expostos pelo
  kernel são coletados via `/proc/<pid>/fdinfo`.
- Smoke tests reais: Raspberry Pi 5 Model B (Debian 13, aarch64) e Raspberry Pi
  4 Model B (aarch64), além de Jetson via `/sys/class/devfreq` com driver
  `nvgpu`.
- GCC anterior ao 8 usa `std::experimental::filesystem`; o CMake também liga
  `stdc++fs` para versões GNU anteriores à 9.

### macOS

`apple/display.cpp` monta o `Sample`; `apple/gpu.cpp` monitora a GPU,
`apple/npu.cpp` mede a potência do Neural Engine, `apple/clpc.cpp` lê os ralis
de energia do driver CLPC e `apple/smc.cpp` lê temperatura e ventoinhas.

- **IOKit/IOAccelerator** para descoberta e `PerformanceStatistics`
  (utilização do dispositivo/renderizador/tiler, memória do sistema em uso,
  cenas, divisões, recuperações, tamanho do PB).
- **IOReport** para os P-states da GPU (`GPUPH`): a residência por estado é
  combinada com a tabela DVFS do `pmgr` (`voltage-states9`) para produzir
  frequência e tensão médias ponderadas e a utilização real por residência.
  A energia da GPU vem do canal `GPU Energy` do AGX (nJ) do `Energy Model`.
- **CLPC** (`apple/clpc.cpp`): no macOS 27 o `Energy Model` do PMGR só é
  recalculado para quem tem a entitlement privada
  `com.apple.private.pmgr.nrg.reporting`. O driver CLPC publica os mesmos
  acumuladores sem esse bloqueio, então CPU, GPU, ANE, DRAM, DCS e pacote são
  lidos dele quando disponíveis. A tabela de chaves por SoC e os índices do
  macOS 27 foram portados do macpow (MIT), derivados do macmon. O Neural
  Engine aparece no painel de sistema com potência e temperatura do ANE.
- **SMC** (`apple/smc.cpp`): temperatura da GPU (`Tg*`), do ANE (`Ta*`), da CPU
  (`Tp*`/`Te*`) e do SoC (média de todos os sensores plausíveis), além das
  ventoinhas (`FNum`/`F<n>Ac`). No macOS 27, os canais `GPU Stats/Temperature`
  do IOReport vêm zerados no M4 Pro, por isso o SMC é a fonte real.
- **IOHID** permanece como fallback de temperatura quando o SMC não expõe um
  sensor (incluindo os nomes `PMU TP*g` usados em outros modelos).
- **Memória unificada**: total via `hw.memsize` e usado via `host_statistics64`
  (a mesma conta do btop), exibidos como um medidor no cartão da GPU.
- **Processos**: delta de tempo de GPU por cliente IOGPU, APIs (Metal etc.),
  nome, ordenados por uso, com memória residente via `libproc`
  (`PROC_PIDTASKINFO`). Processos que carregaram uma API de GPU mas não são
  clientes do IOGPU (OpenCL, por exemplo) são descobertos pelas regiões
  mapeadas com uma varredura incremental em cache e entram como `API only`
  (GPU% `N/A`). No macOS o IOGPU não expõe contadores de engine por processo;
  a coluna `ENGINES` é derivada da API (Metal → `3D,Compute`, OpenCL →
  `Compute`, OpenGL → `3D`).

## Testes

```sh
ctest --test-dir build -C Debug --output-on-failure
```

- `TuiText`: largura UTF-8, truncamento, padding, medidores e quebra de linha.
- `RendererLayout`: garante que cada quadro interativo tem exatamente a largura
  e a altura do terminal, testa o card de seleção e a ajuda lateral.
- `I18n`: valida o catálogo EN/PT e o parsing de idioma.
- `Energy`: conversão de unidades de energia do IOReport (nJ/µJ/mJ) para watts.
- `ClpcKeys`: IDs dos ralis CLPC por SoC e versão do macOS, conferidos contra a
  tabela do macpow/macmon.
- `LinuxGpuFixtures` (Linux): fixtures de V3D/proc e Jetson/devfreq sem
  hardware real.

## Limitações

- APIs por processo indicam a runtime carregada, não provam qual API submeteu
  cada trabalho.
- Percentuais individuais dependem de contadores que o driver exponha; drivers
  antigos podem mostrar `N/A`.
- Temperatura/potência de iGPU dependem do driver (Level Zero no Windows,
  hwmon no Linux). Quando ausentes, o Gtop mostra `N/A`.
- IOReport no macOS é uma API privada, carregada via `dlopen`, e pode mudar
  entre versões. Os IDs CLPC são conhecidos apenas para os SoCs listados e o
  macOS 27; em versões futuras o Gtop volta ao `Energy Model` e mostra `N/A`
  quando ele estiver bloqueado.
- Potências por rali precisam de duas amostras; a primeira pode aparecer como
  `N/A`, igual aos percentuais por processo.
- A potência do ANE não representa percentual de utilização: o IOReport não
  expõe um contador de ocupação do Neural Engine.
- A descoberta de processos por API no macOS é incremental e fica em cache por
  pid; um processo que carregue uma API depois da primeira varredura só aparece
  na próxima execução do Gtop.
- No macOS as engines são derivadas da API, porque o sistema não expõe
  contadores por processo: elas indicam o que a API pode usar, não qual engine
  estava ocupada naquele instante.

Créditos de código adaptado de outros projetos: veja
`THIRD_PARTY_NOTICES.md`.

## Licença

Apache License 2.0. Veja `LICENSE` ou os cabeçalhos dos arquivos.

**Autor**: Ruaneri Portela (ruaneriportela@outlook.com)
**Copyright**: 2026

DRM fdinfo: memória residente e alocada não são somadas; aliases legados são
tratados por região. Os deltas são calculados por cliente antes de agrupar PID,
com capacidade de engine e contadores de ciclos quando disponíveis. A memória
por processo pode incluir buffers compartilhados, portanto não equivale ao uso global.

A atribuição de atividade por processo no macOS agrega contextos do mesmo PID
antes da estimativa e espera uma amostra estável quando muda o conjunto de
clientes; processos sem associação física não são anexados a uma GPU arbitrária.
A identidade PCI no Linux conserva o domínio e normaliza apenas zeros à esquerda.
