#include "core/i18n.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <string>

namespace gtop::i18n {
namespace {

struct Entry {
	Text id;
	const char *english;
	const char *portuguese;
};

const Entry kEntries[] = {
	{Text::Usage, "Usage: Gtop [options]", "Uso: Gtop [op\xC3\xA7\xC3\xB5""es]"},
	{Text::UsageDescription, "GPU monitor with a cross-platform terminal UI.",
	 "Monitor de GPU com interface de terminal multiplataforma."},
	{Text::OptionsHeader, "Options:", "Op\xC3\xA7\xC3\xB5""es:"},
	{Text::OptionOnce, "  --once              print one sample and exit",
	 "  --once              imprime uma amostra e sai"},
	{Text::OptionFrames, "  --frames <n>        exit after n samples",
	 "  --frames <n>        sai ap\xC3\xB3s n amostras"},
	{Text::OptionInterval,
	 "  --interval <value>  refresh interval (500ms, 2s, 1000)",
	 "  --interval <valor>  intervalo de atualiza\xC3\xA7\xC3\xA3o (500ms, 2s, 1000)"},
	{Text::OptionNoClear, "  --no-clear          append frames instead of redrawing",
	 "  --no-clear          acrescenta quadros em vez de redesenhar"},
	{Text::OptionNoAltScreen,
	 "  --no-alt-screen     do not use the alternate screen buffer",
	 "  --no-alt-screen     n\xC3\xA3o usa a tela alternativa"},
	{Text::OptionNoColor, "  --no-color          disable ANSI colors",
	 "  --no-color          desativa cores ANSI"},
	{Text::OptionColor, "  --color             force ANSI colors",
	 "  --color             for\xC3\xA7""a cores ANSI"},
	{Text::OptionAscii, "  --ascii             ASCII-only borders and charts",
	 "  --ascii             bordas e gr\xC3\xA1""ficos somente ASCII"},
	{Text::OptionLang, "  --lang <code>       language: en_US, pt_BR or auto",
	 "  --lang <c\xC3\xB3""digo>     idioma: en_US, pt_BR ou auto"},
	{Text::OptionHelp, "  -h, --help          show this help",
	 "  -h, --help          mostra esta ajuda"},
	{Text::OptionVersion, "  -v, --version       show the version",
	 "  -v, --version       mostra a vers\xC3\xA3o"},
	{Text::KeysHint, "Keys: q quit, r refresh, +/- interval, p pause, h help",
	 "Teclas: q sair, r atualizar, +/- intervalo, p pausar, h ajuda"},
	{Text::ErrorIntervalValue,
	 "--interval requires a value (for example 500ms or 2s)",
	 "--interval requer um valor (por exemplo 500ms ou 2s)"},
	{Text::ErrorInvalidInterval, "invalid --interval value: {}",
	 "valor inv\xC3\xA1lido para --interval: {}"},
	{Text::ErrorFramesValue, "--frames requires a positive integer",
	 "--frames requer um inteiro positivo"},
	{Text::ErrorInvalidFrames, "invalid --frames value: {}",
	 "valor inv\xC3\xA1lido para --frames: {}"},
	{Text::ErrorUnknownOption, "unknown option: {}", "op\xC3\xA7\xC3\xA3o desconhecida: {}"},
	{Text::ErrorLangValue, "--lang requires a value (en_US, pt_BR or auto)",
	 "--lang requer um valor (en_US, pt_BR ou auto)"},
	{Text::ErrorInvalidLang, "invalid language: {}", "idioma inv\xC3\xA1lido: {}"},
	{Text::UseHelp, "Use --help for usage.", "Use --help para ver o uso."},

	{Text::Help, "Help", "Ajuda"},
	{Text::HelpQuit, "Quit", "Sair"},
	{Text::HelpRefresh, "Refresh now", "Atualizar agora"},
	{Text::HelpFasterSlower, "Faster / slower refresh",
	 "Atualiza\xC3\xA7\xC3\xA3o mais r\xC3\xA1pida / lenta"},
	{Text::HelpPause, "Pause / resume sampling", "Pausar / retomar amostragem"},
	{Text::HelpToggle, "Toggle this help", "Alternar esta ajuda"},
	{Text::HelpOnce, "Print a single sample and exit", "Imprime uma amostra e sai"},
	{Text::HelpNoClear, "Append frames instead of redrawing",
	 "Acrescenta quadros em vez de redesenhar"},
	{Text::HelpAscii, "Use ASCII-only borders and charts",
	 "Usa bordas e gr\xC3\xA1""ficos somente ASCII"},
	{Text::Processes, "Processes", "Processos"},
	{Text::Engines, "Engines", "Engines"},
	{Text::Engine, "Engine", "Engine"},
	{Text::Busy, "Busy", "Uso"},
	{Text::NoClients, "No GPU clients visible", "Nenhum cliente de GPU vis\xC3\xADvel"},
	{Text::NoGpuTitle, "No GPU detected", "Nenhuma GPU detectada"},
	{Text::NoAdapters, "No supported GPU adapters were found.",
	 "Nenhum adaptador de GPU suportado foi encontrado."},
	{Text::NoGpuHint,
	 "Check the driver tools for your platform (DXGI, /sys/class/drm, nvidia-smi, "
	 "vulkaninfo or IOKit) or run outside a container.",
	 "Verifique as ferramentas do driver da sua plataforma (DXGI, /sys/class/drm, "
	 "nvidia-smi, vulkaninfo ou IOKit) ou execute fora de um cont\xC3\xAAiner."},
	{Text::System, "System", "Sistema"},
	{Text::Truncated, "\xE2\x80\xA6 output truncated; enlarge the terminal",
	 "\xE2\x80\xA6 sa\xC3\xAD""da truncada; aumente o terminal"},
	{Text::FooterKeys,
	 "q quit   r refresh   +/- interval   p pause   h help   \xE2\x86\x91\xE2\x86\x93 process   Tab GPU",
	 "q sair   r atualizar   +/- intervalo   p pausar   h ajuda   \xE2\x86\x91\xE2\x86\x93 processo   Tab GPU"},
	{Text::FooterKeysCompact, "q quit   h help   \xE2\x86\x91\xE2\x86\x93 process   Tab GPU",
	 "q sair   h ajuda   \xE2\x86\x91\xE2\x86\x93 processo   Tab GPU"},
	{Text::Paused, "PAUSED", "PAUSADO"},
	{Text::Sample, "sample", "amostra"},
	{Text::Uptime, "up", "ativo"},
	{Text::MoreProcesses, "+ {} more processes", "+ {} processos"},
	{Text::SelectedProcess, "Selected process", "Processo selecionado"},
	{Text::NoSelection, "No process selected", "Nenhum processo selecionado"},
	{Text::DetailPid, "PID", "PID"},
	{Text::DetailApi, "API", "API"},
	{Text::DetailEngines, "Engines", "Engines"},
	{Text::DetailMemory, "Memory", "Mem\xC3\xB3ria"},
	{Text::DetailAdapter, "Adapter", "Adaptador"},
	{Text::MoreProcessesAbove, "+ {} above", "+ {} acima"},
	{Text::HelpMoveProcess, "Move between processes", "Move entre processos"},
	{Text::HelpSwitchGpu, "Switch GPU", "Trocar de GPU"},
	{Text::HelpSelectProcess, "Select / deselect process",
	 "Selecionar / desselecionar processo"},

	{Text::LabelGpu, "GPU", "GPU"},
	{Text::LabelVram, "VRAM", "VRAM"},
	{Text::LabelShared, "Shared", "Compart."},
	{Text::LabelEncoder, "Encoder", "Codificador"},
	{Text::LabelDecoder, "Decoder", "Decodificador"},
	{Text::LabelTemp, "Temp", "Temp"},
	{Text::LabelPower, "Power", "Pot\xC3\xAAncia"},
	{Text::LabelClock, "Clock", "Clock"},
	{Text::LabelMemClock, "Mem clock", "Clock mem"},
	{Text::LabelMemBus, "Mem bus", "Mem bus"},
	{Text::LabelProcesses, "Processes", "Processos"},
	{Text::LabelDedicated, "Dedicated", "Dedicada"},
	{Text::LabelSharedMax, "Shared max", "Compart. m\xC3\xA1x"},
	{Text::LabelFrequency, "Frequency", "Frequ\xC3\xAAncia"},
	{Text::LabelLocalMem, "Local mem", "Mem. local"},
	{Text::LabelGtBusy, "GT busy", "Uso GT"},
	{Text::LabelTemperature, "Temperature", "Temperatura"},
	{Text::LabelTelemetry, "Telemetry", "Telemetria"},
	{Text::LabelLoad, "Load", "Carga"},
	{Text::LabelMaxClock, "Max clock", "Clock m\xC3\xA1x"},
	{Text::LabelDevice, "Device", "Dispositivo"},
	{Text::LabelRenderer, "Renderer", "Renderizador"},
	{Text::LabelTiler, "Tiler", "Tiler"},
	{Text::LabelFreq, "Freq", "Freq"},
	{Text::LabelVoltage, "Voltage", "Tens\xC3\xA3o"},
	{Text::LabelSysMem, "Sys mem", "Mem. sist."},
	{Text::LabelInUse, "In use", "Em uso"},
	{Text::LabelDriver, "Driver", "Driver"},
	{Text::LabelPbAlloc, "PB alloc", "Aloc. PB"},
	{Text::LabelTiled, "Tiled", "Tiled"},
	{Text::LabelSplits, "Splits", "Divis\xC3\xB5""es"},
	{Text::LabelRecoveries, "Recoveries", "Recupera\xC3\xA7\xC3\xB5""es"},
	{Text::LabelNeuralEngine, "Neural Engine", "Neural Engine"},
	{Text::LabelVideoCoreQueues, "VideoCore queues", "Filas VideoCore"},
	{Text::LabelQueue, "Queue", "Fila"},
	{Text::LabelJobs, "Jobs", "Jobs"},
	{Text::LabelGpuStatsUnavailable, "gpu_stats unavailable",
	 "gpu_stats indispon\xC3\xADvel"},
	{Text::LabelUnavailable, "unavailable", "indispon\xC3\xADvel"},
	{Text::LabelVulkanOnly, "N/A (Vulkan only)", "N/A (s\xC3\xB3 Vulkan)"},
	{Text::LabelGpuNvml, "GPU (NVML)", "GPU (NVML)"},
	{Text::LabelFan, "Fan", "Ventoinha"},
	{Text::LabelSocTemp, "SoC temp", "Temp. SoC"},
	{Text::LabelUnifiedMem, "Unified mem", "Mem. unificada"},
	{Text::LabelCpuPower, "CPU power", "Pot\xC3\xAAncia CPU"},
	{Text::LabelDramPower, "DRAM power", "Pot\xC3\xAAncia DRAM"},
	{Text::LabelPackagePower, "Package", "Pacote"},

	{Text::SourceApiOnly, "API loaded; GPU assignment/use N/A",
	 "API carregada; atribui\xC3\xA7\xC3\xA3o/uso da GPU N/A"},
	{Text::SourceDrmFdinfo, "DRM fdinfo", "DRM fdinfo"},
	{Text::SourceDrmEngineDelta, "DRM fdinfo / engine-time delta",
	 "DRM fdinfo / delta de tempo de engine"},
	{Text::SourcePdh, "GPU Engine / PDH", "GPU Engine / PDH"},
	{Text::SourcePdhPending, "GPU Engine / PDH (no data yet)",
	 "GPU Engine / PDH (sem dados ainda)"},
	{Text::SourceIogpu, "IOGPU client time", "tempo de cliente IOGPU"},
	{Text::MessageNoDxgi, "No hardware DXGI adapters found.",
	 "Nenhum adaptador DXGI de hardware encontrado."},
	{Text::MessageDxgiFailed, "DXGI adapter discovery failed.",
	 "Falha ao descobrir adaptadores DXGI."},
	{Text::MessageNoDrm, "No DRM GPU found in /sys/class/drm.",
	 "Nenhuma GPU DRM encontrada em /sys/class/drm."},
	{Text::MessageNoIoAccelerator, "No IOAccelerator GPU found.",
	 "Nenhuma GPU IOAccelerator encontrada."},
	{Text::MessageNoProvider, "No GPU provider available for this platform.",
	 "Nenhum provedor de GPU dispon\xC3\xADvel para esta plataforma."},
	{Text::NoteIntelTelemetryUnavailable,
	 "Clock, power and temperature are not exposed by the Intel driver on this system.",
	 "Clock, pot\xC3\xAAncia e temperatura n\xC3\xA3o s\xC3\xA3o expostos pelo driver Intel neste sistema."},
	{Text::NoteNoTelemetry, "No telemetry exposed by this driver.",
	 "Nenhuma telemetria exposta por este driver."},
};

using Table = std::array<const char *, static_cast<size_t>(Text::Count)>;

struct Tables {
	Table english{};
	Table portuguese{};
	Tables() {
		for (const auto &entry : kEntries) {
			const auto index = static_cast<size_t>(entry.id);
			english[index] = entry.english;
			portuguese[index] = entry.portuguese;
		}
	}
};

const Tables &tables() {
	static const Tables value;
	return value;
}

Language gLanguage = Language::EnUS;

std::string normalize(std::string value) {
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	std::replace(value.begin(), value.end(), '-', '_');
	if (const auto dot = value.find('.'); dot != std::string::npos) value.resize(dot);
	return value;
}

} // namespace

Language parseLanguage(const std::string &value, bool &ok) {
	const std::string normalized = normalize(value);
	if (normalized == "en" || normalized == "en_us" || normalized == "en_gb" ||
	    normalized == "english") {
		ok = true;
		return Language::EnUS;
	}
	if (normalized == "pt" || normalized == "pt_br" || normalized == "pt_pt" ||
	    normalized == "portuguese" || normalized == "portugues" ||
	    normalized == "portugu\xC3\xAAs") {
		ok = true;
		return Language::PtBR;
	}
	ok = false;
	return Language::EnUS;
}

Language fromEnvironment() {
	for (const char *name : {"GTOP_LANG", "LC_ALL", "LC_MESSAGES", "LANG"}) {
		const char *raw = std::getenv(name);
		if (!raw || !*raw) continue;
		bool ok = false;
		const Language parsed = parseLanguage(raw, ok);
		if (ok) return parsed;
		const std::string value = normalize(raw);
		if (value.rfind("pt", 0) == 0) return Language::PtBR;
		if (value.rfind("en", 0) == 0) return Language::EnUS;
	}
	return Language::EnUS;
}

void setLanguage(Language language) { gLanguage = language; }

Language language() { return gLanguage; }

std::string languageName(Language language) {
	return language == Language::PtBR ? "Portugu\xC3\xAAs (Brasil)" : "English (US)";
}

const char *tr(Text id) {
	const auto index = static_cast<size_t>(id);
	if (index >= static_cast<size_t>(Text::Count)) return "";
	const Tables &value = tables();
	const char *translated =
		gLanguage == Language::PtBR ? value.portuguese[index] : value.english[index];
	return translated ? translated : "";
}

std::string tr(Text id, std::initializer_list<std::string> arguments) {
	std::string result = tr(id);
	for (const auto &argument : arguments) {
		const auto position = result.find("{}");
		if (position == std::string::npos) break;
		result.replace(position, 2, argument);
	}
	return result;
}

} // namespace gtop::i18n
