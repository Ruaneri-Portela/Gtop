# Guia de uso

[Início](../../README.pt-BR.md) · [English](../usage.md)

## Comandos

Execute o binário no diretório de compilação ou adicione-o ao PATH.

```sh
Gtop
Gtop --once
Gtop --frames 3 --no-clear
Gtop --interval 500ms
Gtop --lang en_US
Gtop --lang pt_BR
Gtop --ascii --no-color
```

| Opção | Significado |
| --- | --- |
| --once | Imprimir uma amostra e sair |
| --frames N | Sair após N amostras |
| --interval VALOR | 100–60000 ms, inteiro em ms ou sufixo ms/s |
| --no-clear | Acrescentar quadros |
| --no-alt-screen | Desativar tela alternativa |
| --no-color / --color | Desativar / forçar cores ANSI |
| --ascii | Bordas e medidores ASCII |
| --lang CÓDIGO | en_US, pt_BR ou auto |
| -h / --help | Exibir ajuda |
| -v / --version | Exibir versão |

As formas com sinal de igual também são aceitas para interval, frames e lang. O intervalo padrão é 1000 ms. A coleta pode levar mais tempo que o solicitado.

## Ambiente

| Variável | Finalidade |
| --- | --- |
| GTOP_LANG | Idioma preferido, seguido por LC_ALL, LC_MESSAGES e LANG |
| NO_COLOR | Desativar cores por padrão |
| GTOP_DISABLE_OPENCL=1 | Desativar inventário OpenCL inicial |
| GTOP_DISABLE_NVIDIA_SMI=1 | Desativar consultas NVIDIA SMI no Linux |
| GTOP_DISABLE_VULKANINFO=1 | Desativar inventário Vulkan no Linux |
| GTOP_SYSFS_ROOT | Substituir /sys em fixtures Linux |
| GTOP_PROC_ROOT | Substituir /proc em fixtures Linux |

As substituições destinam-se a testes, não a acessar hardware do host. A interface usa inglês se nenhum idioma reconhecido for selecionado.

## Terminal e solução de problemas

Os controles estão no [README](../../README.pt-BR.md#controles). Terminais largos exibem ajuda lateral; estreitos, acima do conteúdo. Terminais baixos podem ocultar tabelas extras. Identidade da GPU e PID preservam a seleção quando possível. Atividade desconhecida deixa lacunas no histórico.

Use várias amostras para métricas por delta. Sensores ausentes podem refletir limitações do driver ou permissões, não uma falha. Experimente ASCII/monocromático para problemas de terminal. Consulte a [matriz de compatibilidade](compatibility.md) e a [referência de telemetria](telemetry.md) antes de comparar métricas.
