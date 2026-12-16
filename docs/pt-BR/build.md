# Compilação e testes

[Início](../../README.pt-BR.md) · [English](../build.md)

## Requisitos

CMake 3.16+, C++17 e compilador nativo. Linux requer cabeçalhos de userspace; Windows requer Windows SDK; macOS vincula IOKit e CoreFoundation. SDKs dos fabricantes e pacotes de desenvolvimento OpenCL são opcionais.

### Linux

```sh
sudo apt install build-essential cmake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Gtop
```

O comando de instalação é para sistemas baseados em Debian, incluindo Raspberry Pi OS. NVIDIA SMI e vulkaninfo são utilitários opcionais fornecidos pelos drivers/distribuições.

### Windows

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel
.\build\Release\Gtop.exe
```

Use um terminal de desenvolvimento do Visual Studio. Para Ninja ou outro gerador de configuração única, defina CMAKE_BUILD_TYPE=Release e execute build/Gtop.exe. O CMake verifica as declarações D3DKMT; interfaces ausentes no SDK/WDK desativam apenas os coletores opcionais correspondentes.

### macOS

```sh
xcode-select --install
# Instale o CMake separadamente se necessário.
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Gtop
```

A telemetria privada pode mudar entre versões. Não desative proteções do sistema para preencher métricas opcionais.

## Testes

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

| Teste | Cobertura |
| --- | --- |
| GpuArchitecture | Identificação de arquiteturas e inventário |
| TuiText | Largura UTF-8, truncamento e medidores |
| RendererLayout | Layout e seleção |
| I18n | Catálogo e interpretação de idioma |
| Energy | Conversão de energia/potência |
| ClpcKeys | Mapeamentos CLPC |
| SmcValue | Decodificação SMC |
| Api | Normalização de APIs |
| LinuxGpuFixtures | Telemetria simulada DRM, V3D, Jetson, AMD e HD 3000 |

A fixture Linux executa sem GPU física. A existência de um teste não comprova que a compilação passou. Valide leituras em repouso e carga, múltiplos adaptadores, encerramento de processos e sensores ausentes em hardware real. Informe sistema, driver, GPU e comando exato nos resultados.
