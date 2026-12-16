# User guide

[Home](../README.md) · [Português (Brasil)](pt-BR/usage.md)

## Commands

Run the executable from its build directory or add it to PATH.

```sh
Gtop
Gtop --once
Gtop --frames 3 --no-clear
Gtop --interval 500ms
Gtop --lang en_US
Gtop --lang pt_BR
Gtop --ascii --no-color
```

| Option | Meaning |
| --- | --- |
| --once | Print one sample and exit |
| --frames N | Exit after N samples |
| --interval VALUE | 100–60000 ms, integer milliseconds or ms/s suffix |
| --no-clear | Append frames |
| --no-alt-screen | Disable alternate screen |
| --no-color / --color | Disable / force ANSI color |
| --ascii | ASCII borders and meters |
| --lang CODE | en_US, pt_BR or auto |
| -h / --help | Show help |
| -v / --version | Show version |

Equals-sign forms are accepted for interval, frames and lang. Default interval is 1000 ms. Actual sampling may take longer than requested.

## Environment

| Variable | Purpose |
| --- | --- |
| GTOP_LANG | Preferred language, followed by LC_ALL, LC_MESSAGES and LANG |
| NO_COLOR | Disable color by default |
| GTOP_DISABLE_OPENCL=1 | Disable startup OpenCL inventory |
| GTOP_DISABLE_NVIDIA_SMI=1 | Disable Linux NVIDIA SMI queries |
| GTOP_DISABLE_VULKANINFO=1 | Disable Linux Vulkan inventory |
| GTOP_SYSFS_ROOT | Linux fixture /sys override |
| GTOP_PROC_ROOT | Linux fixture /proc override |

Fixture overrides are for testing, not access to host hardware. The UI falls back to English if no recognized locale is selected.

## Terminal behavior and troubleshooting

Controls are in the [README](../README.md#controls). Wide terminals display help at the side; narrow terminals display it above content. Short terminals may hide extra tables. GPU identity and PID preserve selection where possible. Unknown activity leaves history gaps.

Use multiple samples for delta-based metrics. Missing sensors can reflect driver limitations or permissions, not a failure. Try ASCII/monochrome mode for terminal issues. Check the [compatibility matrix](compatibility.md) and [telemetry reference](telemetry.md) before comparing metrics.
