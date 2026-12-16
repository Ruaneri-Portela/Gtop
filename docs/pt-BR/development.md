# Guia de desenvolvimento

[Início](../../README.pt-BR.md) · [English](../development.md)

## Estrutura do código

| Diretório | Responsabilidade |
| --- | --- |
| app/ | CLI, laço de amostragem e estado |
| core/ | Modelo Sample, interface de provedor, formatação, identificação, inventário OpenCL e i18n |
| tui/ | Terminal, UTF-8, tema, renderer e layout |
| windows/ | DXGI/PDH/WDDM e APIs dos fabricantes |
| linux/ | DRM/sysfs/proc e coletores de fabricantes/embarcados |
| apple/ | IOKit, IOReport, IOHID, SMC, CLPC, NPU |
| tests/ | Testes unitários e fixtures Linux simuladas |

Coletores implementam GpuProvider::sample() (core/provider.hpp) e retornam objetos Sample, GpuInfo, Metric, ProcessRow e Table de core/model.hpp. Eles não imprimem a interface. O renderer não depende das APIs dos drivers.

## Checklist de coletores

1. Descobrir adaptadores com identidade nativa estável e associar telemetria sem ambiguidades.
2. Usar interfaces somente leitura e priorizar medições nativas.
3. Converter unidades explicitamente; validar valores finitos, reinícios e intervalos.
4. Separar capacidade, alocação, residência e atividade.
5. Distinguir métricas indisponíveis de zero. Evitar valores obsoletos e suporte inventado.
6. Limitar chamadas externas; fechar handles e recursos. Manter bibliotecas opcionais.
7. Adicionar fixtures determinísticas para parsing, múltiplos adaptadores, valores ausentes e mudanças de contadores.

O catálogo i18n é indexado por core/i18n.hpp e implementado em core/i18n.cpp. Atualize inglês e português juntos nos textos compartilhados; alguns rótulos específicos dos drivers permanecem em inglês.

## Documentação e testes

O inglês é a versão principal. Atualize o guia correspondente em português quando o comportamento mudar. Mantenha afirmações de compatibilidade condicionais e separe implementação de validação. Execute [CTest](build.md) e verifique sensores físicos antes de declarar suporte completo. Preserve a atribuição nos [créditos de terceiros](../../THIRD_PARTY_NOTICES.pt-BR.md).
