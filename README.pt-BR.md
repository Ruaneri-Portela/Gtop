# Gtop

[English](README.md) | **Português (Brasil)**

Monitor nativo de GPUs para Windows, Linux e macOS, escrito em C++17. O Gtop combina contadores do sistema operacional com telemetria dos fabricantes em uma interface responsiva de terminal.

## Recursos

- Utilização, clocks gráficos e da memória, temperatura, potência, ventoinha e memória por adaptador, quando disponíveis.
- Atividade por engine, processos e tabelas específicas do driver.
- Navegação entre GPUs, histórico de utilização, seleção persistente de processos e pausa.
- Interface UTF-8 responsiva, alternativa ASCII, cores ANSI opcionais e idiomas inglês/português.
- Amostras únicas e registro de múltiplos quadros.
- Inventário OpenCL opcional sem SDK obrigatório.

Leituras indisponíveis não são substituídas por valores inventados. A disponibilidade depende do hardware, driver, permissões e versão do sistema.

## Início rápido

Instale CMake 3.16+ e um compilador C++17. Use Visual Studio e Windows SDK no Windows, GCC ou Clang no Linux e Xcode Command Line Tools no macOS.

```sh
git clone https://github.com/Ruaneri-Portela/Gtop.git
cd Gtop
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Linux e macOS:

```sh
./build/Gtop
./build/Gtop --once
./build/Gtop --interval 500ms
```

Windows (gerador Visual Studio):

```powershell
.\build\Release\Gtop.exe
.\build\Release\Gtop.exe --once
```

## Famílias de GPU

| Arquitetura | Principais fontes de telemetria |
| --- | --- |
| Intel Gen6 / Sandy Bridge (HD 3000) | i915, WDDM, IOAccelerator |
| Intel Xe-LP (Iris Xe) | i915/xe, Level Zero, PDH |
| NVIDIA Ampere / Blackwell | NVIDIA SMI, NVML, DRM, WDDM |
| AMD TeraScale2 / VLIW5 | Radeon, hwmon, ADL Overdrive 5 |
| AMD RDNA2 | AMDGPU, hwmon, ADL PMLog |
| Apple G16 | IOKit, IOReport, SMC, CLPC |
| Broadcom VideoCore | V3D/DRM |
| NVIDIA Jetson | nvgpu/devfreq |

A tabela descreve caminhos implementados, não uma matriz de testes físicos concluída. Veja [compatibilidade](docs/pt-BR/compatibility.md).

## Controles

| Tecla | Ação |
| --- | --- |
| Q / Ctrl+C | Sair |
| Cima / Baixo | Processo anterior / próximo |
| Page Up / Page Down | Pular 10 processos |
| Home / End | Primeiro / último processo |
| Tab / Shift+Tab, Esquerda / Direita | Trocar GPU |
| Enter / Esc | Selecionar / desselecionar |
| R | Atualizar |
| + / - | Atualização mais rápida / lenta |
| P / Espaço | Pausar / retomar |
| H / ? | Alternar ajuda |

## Documentação

| Guia | Português | English |
| --- | --- | --- |
| Compilação e testes | [Compilação](docs/pt-BR/build.md) | [Build](docs/build.md) |
| Uso e CLI | [Uso](docs/pt-BR/usage.md) | [Usage](docs/usage.md) |
| Hardware | [Compatibilidade](docs/pt-BR/compatibility.md) | [Compatibility](docs/compatibility.md) |
| Métricas e amostragem | [Telemetria](docs/pt-BR/telemetry.md) | [Telemetry](docs/telemetry.md) |
| Windows | [Coletores](docs/pt-BR/platforms/windows.md) | [Collectors](docs/platforms/windows.md) |
| Linux | [Coletores](docs/pt-BR/platforms/linux.md) | [Collectors](docs/platforms/linux.md) |
| macOS | [Coletores](docs/pt-BR/platforms/macos.md) | [Collectors](docs/platforms/macos.md) |
| Código e contribuição | [Desenvolvimento](docs/pt-BR/development.md) | [Development](docs/development.md) |

## Licença

Os cabeçalhos do código identificam a licença como [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0). Veja os [créditos de terceiros](THIRD_PARTY_NOTICES.pt-BR.md).

Copyright 2026 Ruaneri Portela.
