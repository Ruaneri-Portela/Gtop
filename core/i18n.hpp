#pragma once

#include <initializer_list>
#include <string>

namespace gtop::i18n {

enum class Language { EnUS, PtBR };

// Textos visíveis ao usuário. Mantenha Count por último.
enum class Text {
	// Linha de comando
	Usage,
	UsageDescription,
	OptionsHeader,
	OptionOnce,
	OptionFrames,
	OptionInterval,
	OptionNoClear,
	OptionNoAltScreen,
	OptionNoColor,
	OptionColor,
	OptionAscii,
	OptionLang,
	OptionHelp,
	OptionVersion,
	KeysHint,
	ErrorIntervalValue,
	ErrorInvalidInterval,
	ErrorFramesValue,
	ErrorInvalidFrames,
	ErrorUnknownOption,
	ErrorLangValue,
	ErrorInvalidLang,
	UseHelp,

	// Interface
	Help,
	HelpQuit,
	HelpRefresh,
	HelpFasterSlower,
	HelpPause,
	HelpToggle,
	HelpOnce,
	HelpNoClear,
	HelpAscii,
	Processes,
	Engines,
	Engine,
	Busy,
	NoClients,
	NoGpuTitle,
	NoAdapters,
	NoGpuHint,
	System,
	Truncated,
	FooterKeys,
	FooterKeysCompact,
	Paused,
	Sample,
	Uptime,
	MoreProcesses,
	SelectedProcess,
	NoSelection,
	DetailPid,
	DetailApi,
	DetailEngines,
	DetailMemory,
	DetailAdapter,
	MoreProcessesAbove,
	HelpMoveProcess,
	HelpSwitchGpu,
	HelpSelectProcess,

	// Métricas e tabelas
	LabelGpu,
	LabelVram,
	LabelShared,
	LabelEncoder,
	LabelDecoder,
	LabelTemp,
	LabelPower,
	LabelClock,
	LabelMemClock,
	LabelMemBus,
	LabelProcesses,
	LabelDedicated,
	LabelSharedMax,
	LabelFrequency,
	LabelLocalMem,
	LabelGtBusy,
	LabelTemperature,
	LabelTelemetry,
	LabelLoad,
	LabelMaxClock,
	LabelDevice,
	LabelRenderer,
	LabelTiler,
	LabelFreq,
	LabelVoltage,
	LabelSysMem,
	LabelInUse,
	LabelDriver,
	LabelPbAlloc,
	LabelTiled,
	LabelSplits,
	LabelRecoveries,
	LabelNeuralEngine,
	LabelVideoCoreQueues,
	LabelQueue,
	LabelJobs,
	LabelGpuStatsUnavailable,
	LabelUnavailable,
	LabelVulkanOnly,
	LabelGpuNvml,
	LabelFan,
	LabelSocTemp,
	LabelUnifiedMem,
	LabelCpuPower,
	LabelDramPower,
	LabelPackagePower,

	// Origens e mensagens
	SourceApiOnly,
	SourceDrmFdinfo,
	SourceDrmEngineDelta,
	SourcePdh,
	SourcePdhPending,
	SourceIogpu,
	MessageNoDxgi,
	MessageDxgiFailed,
	MessageNoDrm,
	MessageNoIoAccelerator,
	MessageNoProvider,
	NoteIntelTelemetryUnavailable,
	NoteNoTelemetry,

	Count
};

// Retorna EnUS quando o código não é reconhecido e ok = false.
Language parseLanguage(const std::string &value, bool &ok);
Language fromEnvironment();

void setLanguage(Language language);
Language language();

std::string languageName(Language language);

const char *tr(Text id);
std::string tr(Text id, std::initializer_list<std::string> arguments);

} // namespace gtop::i18n
