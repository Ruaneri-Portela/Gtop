#define NOMINMAX
#include <windows.h>
#include <dxgi1_4.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <pdh.h>

#include "core/api.hpp"
#include "core/gpu_arch.hpp"
#include "core/format.hpp"
#include "core/i18n.hpp"
#include "core/provider.hpp"
#include "levelzero.hpp"
#include "adl.hpp"
#include "legacy_stats.hpp"
#include "nvml.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cwctype>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kGpuEnginePath[] = L"\\GPU Engine(*)\\Utilization Percentage";
constexpr wchar_t kGpuMemoryPath[] = L"\\GPU Adapter Memory(*)\\Dedicated Usage";
constexpr wchar_t kGpuSharedMemoryPath[] = L"\\GPU Adapter Memory(*)\\Shared Usage";
constexpr wchar_t kGpuProcessMemoryPath[] = L"\\GPU Process Memory(*)\\Local Usage";
constexpr wchar_t kGpuProcessSharedMemoryPath[] =
	L"\\GPU Process Memory(*)\\Non Local Usage";

struct EngineCounter {
	DWORD pid = 0;
	std::wstring luid;
	std::wstring engine;
	double percent = 0;
};

struct PdhReading {
	std::vector<EngineCounter> engines;
	std::map<std::wstring, double> memoryMiB;
	std::map<std::wstring, double> sharedMemoryMiB;
	std::map<std::wstring, std::map<DWORD, double>> processMemoryMiB;
};

enum class InstanceKind { Engine, AdapterMemory, ProcessMemory };

std::string utf8(const std::wstring &value) {
	if (value.empty()) return {};
	const int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0,
	                                   nullptr, nullptr);
	if (size <= 1) return {};
	std::string result(static_cast<size_t>(size), '\0');
	WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, result.data(), size, nullptr,
	                   nullptr);
	result.pop_back();
	return result;
}

std::wstring lower(std::wstring value) {
	std::transform(value.begin(), value.end(), value.begin(),
	               [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
	return value;
}

bool parseInstance(const std::wstring &path, InstanceKind kind, DWORD &pid,
                   std::wstring &luid, std::wstring &engine) {
	const auto open = path.find(L'(');
	const auto close = path.rfind(L')');
	if (open == std::wstring::npos || close == std::wstring::npos || close <= open)
		return false;
	const std::wstring instance = path.substr(open + 1, close - open - 1);
	const auto luidAt = instance.find(L"luid_");
	if (luidAt == std::wstring::npos) return false;
	auto physAt = instance.find(L"_phys", luidAt);
	if (physAt == std::wstring::npos) physAt = instance.size();
	luid = lower(instance.substr(luidAt, physAt - luidAt));
	if (kind == InstanceKind::AdapterMemory) return true;
	const auto pidAt = instance.find(L"pid_");
	if (pidAt == std::wstring::npos) return false;
	try {
		pid = static_cast<DWORD>(std::stoul(instance.substr(pidAt + 4)));
	} catch (...) {
		return false;
	}
	if (kind == InstanceKind::ProcessMemory) return true;
	const auto engineAt = instance.find(L"_engtype_", luidAt);
	engine = engineAt == std::wstring::npos ? L"GPU" : instance.substr(engineAt + 9);
	if (engine.empty()) engine = L"GPU";
	return true;
}

// Mantém uma consulta PDH viva entre amostras. Instâncias mudam quando
// processos abrem/fecham, então os contadores são sincronizados a cada leitura.
class GpuPdhQuery {
public:
	GpuPdhQuery() {
		if (PdhOpenQueryW(nullptr, 0, &query_) != ERROR_SUCCESS) {
			query_ = nullptr;
			return;
		}
		sync(engineCounters_, kGpuEnginePath, InstanceKind::Engine);
		sync(memoryCounters_, kGpuMemoryPath, InstanceKind::AdapterMemory);
		sync(sharedMemoryCounters_, kGpuSharedMemoryPath,
		     InstanceKind::AdapterMemory);
		sync(processMemoryCounters_, kGpuProcessMemoryPath,
		     InstanceKind::ProcessMemory);
		sync(processSharedMemoryCounters_, kGpuProcessSharedMemoryPath,
		     InstanceKind::ProcessMemory);
		if (PdhCollectQueryData(query_) == ERROR_SUCCESS) {
			// Uma janela curta de baseline deixa a primeira amostra útil
			// (inclusive em --once) sem esperar o intervalo completo da TUI.
			Sleep(250);
			if (PdhCollectQueryData(query_) == ERROR_SUCCESS) {
				readEngines(initialEngines_);
				primed_ = true;
			}
		}
	}

	~GpuPdhQuery() {
		if (query_) PdhCloseQuery(query_);
	}

	PdhReading read() {
		PdhReading result;
		if (!query_) return result;
		sync(engineCounters_, kGpuEnginePath, InstanceKind::Engine);
		sync(memoryCounters_, kGpuMemoryPath, InstanceKind::AdapterMemory);
		sync(sharedMemoryCounters_, kGpuSharedMemoryPath,
		     InstanceKind::AdapterMemory);
		sync(processMemoryCounters_, kGpuProcessMemoryPath,
		     InstanceKind::ProcessMemory);
		sync(processSharedMemoryCounters_, kGpuProcessSharedMemoryPath,
		     InstanceKind::ProcessMemory);
		if (primed_ && !baselineConsumed_) {
			// Primeira leitura: usa o baseline curto do construtor.
			baselineConsumed_ = true;
			result.engines = std::move(initialEngines_);
			initialEngines_.clear();
			readMemory(result);
			return result;
		}
		if (PdhCollectQueryData(query_) != ERROR_SUCCESS) return result;

		// Memória é um valor instantâneo e já é válida na primeira coleta.
		readMemory(result);

		// Contadores de taxa precisam de duas coletas para um delta confiável.
		if (!primed_) {
			primed_ = true;
			return result;
		}
		readEngines(result.engines);
		return result;
	}

private:
	struct Entry {
		PDH_HCOUNTER counter = nullptr;
		std::wstring path;
		std::wstring luid;
		std::wstring engine;
		DWORD pid = 0;
	};

	void readMemory(PdhReading &result) {
		const auto readCounters = [](const std::vector<Entry> &entries,
		                             auto &target, auto &&key) {
			for (const auto &entry : entries) {
				PDH_FMT_COUNTERVALUE value{};
				DWORD type = 0;
				if (PdhGetFormattedCounterValue(entry.counter, PDH_FMT_DOUBLE, &type,
				                                &value) != ERROR_SUCCESS)
					continue;
				// 1 = PDH_CSTATUS_NEW_DATA; some SDK headers do not expose the name.
				if (value.CStatus != ERROR_SUCCESS && value.CStatus != 1) continue;
				if (!std::isfinite(value.doubleValue) || value.doubleValue < 0) continue;
				key(target, entry) += value.doubleValue / 1048576.0;
			}
		};
		readCounters(memoryCounters_, result.memoryMiB,
		             [](auto &map, const Entry &entry) -> double & {
			             return map[entry.luid];
		             });
		readCounters(sharedMemoryCounters_, result.sharedMemoryMiB,
		             [](auto &map, const Entry &entry) -> double & {
			             return map[entry.luid];
		             });
		readCounters(processMemoryCounters_, result.processMemoryMiB,
		             [](auto &map, const Entry &entry) -> double & {
			             return map[entry.luid][entry.pid];
		             });
		readCounters(processSharedMemoryCounters_, result.processMemoryMiB,
		             [](auto &map, const Entry &entry) -> double & {
			             return map[entry.luid][entry.pid];
		             });
	}

	void readEngines(std::vector<EngineCounter> &target) {
		for (const auto &entry : engineCounters_) {
			PDH_FMT_COUNTERVALUE value{};
			DWORD type = 0;
			if (PdhGetFormattedCounterValue(entry.counter, PDH_FMT_DOUBLE, &type,
			                                &value) != ERROR_SUCCESS)
				continue;
			if (value.CStatus != ERROR_SUCCESS && value.CStatus != 1) continue;
			if (!std::isfinite(value.doubleValue)) continue;
			target.push_back({entry.pid, entry.luid, entry.engine,
			                  std::max(0.0, value.doubleValue)});
		}
	}

	void sync(std::vector<Entry> &entries, const wchar_t *wildcard,
	          InstanceKind kind) {
		if (!query_) return;
		DWORD characters = 0;
		PdhExpandWildCardPathW(nullptr, wildcard, nullptr, &characters, 0);
		std::vector<wchar_t> paths(characters);
		if (characters == 0 ||
		    PdhExpandWildCardPathW(nullptr, wildcard, paths.data(), &characters, 0) !=
		        ERROR_SUCCESS)
			return;

		std::set<std::wstring> current;
		for (const wchar_t *path = paths.data(); *path; path += wcslen(path) + 1)
			current.insert(path);

		entries.erase(std::remove_if(entries.begin(), entries.end(),
		                             [&](Entry &entry) {
			                             if (current.count(entry.path)) return false;
			                             PdhRemoveCounter(entry.counter);
			                             return true;
		                             }),
		              entries.end());

		std::set<std::wstring> existing;
		for (const auto &entry : entries) existing.insert(entry.path);
		for (const wchar_t *path = paths.data(); *path; path += wcslen(path) + 1) {
			const std::wstring value(path);
			if (existing.count(value)) continue;
			DWORD pid = 0;
			std::wstring luid, engine;
			if (!parseInstance(value, kind, pid, luid, engine)) continue;
			PDH_HCOUNTER counter = nullptr;
			// Nome em inglês: funciona mesmo em Windows localizado.
			if (PdhAddEnglishCounterW(query_, path, 0, &counter) == ERROR_SUCCESS)
				entries.push_back({counter, value, luid, engine, pid});
		}
	}

	PDH_HQUERY query_ = nullptr;
	std::vector<Entry> engineCounters_;
	std::vector<Entry> memoryCounters_;
	std::vector<Entry> sharedMemoryCounters_;
	std::vector<Entry> processMemoryCounters_;
	std::vector<Entry> processSharedMemoryCounters_;
	std::vector<EngineCounter> initialEngines_;
	bool primed_ = false;
	bool baselineConsumed_ = false;
};

std::wstring luidKey(const LUID &luid) {
	std::wostringstream out;
	out << L"luid_0x" << std::hex << std::setw(8) << std::setfill(L'0')
	    << static_cast<unsigned long>(luid.HighPart) << L"_0x" << std::setw(8)
	    << luid.LowPart;
	return lower(out.str());
}

std::map<DWORD, std::wstring> processNames() {
	std::map<DWORD, std::wstring> result;
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return result;
	PROCESSENTRY32W entry{};
	entry.dwSize = sizeof(entry);
	if (Process32FirstW(snapshot, &entry)) {
		do {
			result[entry.th32ProcessID] = entry.szExeFile;
		} while (Process32NextW(snapshot, &entry));
	}
	CloseHandle(snapshot);
	return result;
}

std::string apiModules(HANDLE process) {
	HMODULE modules[2048];
	DWORD needed = 0;
	if (!EnumProcessModulesEx(process, modules, sizeof(modules), &needed,
	                         LIST_MODULES_ALL))
		return {};
	const DWORD count =
		(std::min<DWORD>)(needed / sizeof(HMODULE), 2048);
	std::string apis;
	for (DWORD i = 0; i < count; ++i) {
		wchar_t module[MAX_PATH]{};
		if (!GetModuleBaseNameW(process, modules[i], module, MAX_PATH)) continue;
		std::wstring name(module);
		std::transform(name.begin(), name.end(), name.begin(),
		               [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
		const auto add = [&](const wchar_t *needle, const char *api) {
			if (name.find(needle) != std::wstring::npos &&
			    apis.find(api) == std::string::npos) {
				if (!apis.empty()) apis += ",";
				apis += api;
			}
		};
		add(L"vulkan-1", "Vulkan");
		add(L"opencl", "OpenCL");
		add(L"opengl32", "OpenGL");
		add(L"d3d9", "Direct3D 9");
		add(L"d3d10", "Direct3D 10");
		add(L"d3d11", "Direct3D 11");
		add(L"d3d12", "Direct3D 12");
		add(L"nvapi", "NVAPI");
		add(L"nvcuda", "CUDA");
	}
	return apis;
}

std::string vendorName(UINT id) {
	switch (id) {
	case 0x8086: return "Intel";
	case 0x10de: return "NVIDIA";
	case 0x1002: return "AMD";
	case 0x1414: return "Microsoft";
	default: return "Vendor 0x" + std::to_string(id);
	}
}

struct AdapterUsage {
	std::map<DWORD, double> perProcess;
	std::map<DWORD, std::string> engines;
	std::map<std::wstring, double> engineBusy;
	double busy = 0;
};

void appendUnique(std::string &target, const std::string &value) {
	if (value.empty()) return;
	if (target.find(value) != std::string::npos) return;
	if (!target.empty()) target += ",";
	target += value;
}

AdapterUsage usageForAdapter(const LUID &luid,
                             const std::vector<EngineCounter> &counters) {
	AdapterUsage result;
	const auto key = luidKey(luid);
	std::map<std::wstring, double> perEngine;
	for (const auto &counter : counters) {
		if (counter.luid != key) continue;
		result.perProcess[counter.pid] += counter.percent;
		perEngine[counter.engine] += counter.percent;
		appendUnique(result.engines[counter.pid], utf8(counter.engine));
	}
	for (auto &[pid, usage] : result.perProcess) {
		(void)pid;
		usage = gtop::fmt::clampPercent(usage);
	}
	for (const auto &[engine, usage] : perEngine) {
		const double value = gtop::fmt::clampPercent(usage);
		result.engineBusy[engine] = value;
		result.busy = std::max(result.busy, value);
	}
	return result;
}

std::string engineLabel(const std::string &engine) {
	if (engine == "Security_" || engine == "Security") return "Security";
	if (engine == "LegacyOverlay") return "Overlay";
	if (engine == "VideoDecode") return "Decode";
	if (engine == "VideoEncode") return "Encode";
	if (engine == "VideoProcessing") return "Video";
	return engine;
}

int enginePriority(const std::string &engine) {
	if (engine == "3D") return 0;
	if (engine == "Compute") return 1;
	if (engine == "Copy") return 2;
	if (engine == "Decode") return 3;
	if (engine == "Encode") return 4;
	if (engine == "Video") return 5;
	if (engine == "Security") return 6;
	if (engine == "Overlay") return 7;
	return 8;
}

const gtop::win::NvmlDevice *matchNvml(
	const std::vector<gtop::win::NvmlDevice> &devices,
                                const std::string &adapterName) {
	auto lowered = [](std::string value) {
		std::transform(value.begin(), value.end(), value.begin(),
		               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return value;
	};
	const std::string wanted = lowered(adapterName);
	const gtop::win::NvmlDevice *match = nullptr;
	for (const auto &device : devices) {
		const std::string candidate = lowered(device.name);
		if (candidate.empty()) continue;
		if (wanted == candidate) {
			if (match) return nullptr;
			match = &device;
		}
	}
	return match;
}

class WindowsProvider final : public gtop::GpuProvider {
public:
	gtop::Sample sample() override {
		gtop::Sample sample;
		sample.platform = "Windows";
		const PdhReading reading = pdh_.read();
		const auto &counters = reading.engines;
		const auto names = processNames();
		const auto nvmlDevices = gtop::win::queryNvml();
		const auto levelZeroReadings = levelZero_.read();
		size_t intelCount = 0;

		IDXGIFactory1 *factory = nullptr;
		const HRESULT result =
			CreateDXGIFactory1(__uuidof(IDXGIFactory1),
			                   reinterpret_cast<void **>(&factory));
		if (FAILED(result) || !factory) {
			sample.messages.push_back(gtop::i18n::tr(gtop::i18n::Text::MessageDxgiFailed));
			return sample;
		}

		// ADL reports PCI identity, not DXGI LUID; avoid ambiguous same-model boards.
		std::map<std::pair<UINT, UINT>, unsigned> amdCounts;
		std::map<std::string, unsigned> nvidiaNames;
		for (UINT i = 0;; ++i) {
			IDXGIAdapter1 *candidate = nullptr;
			if (factory->EnumAdapters1(i, &candidate) != S_OK) break;
			if (!candidate) continue;
			DXGI_ADAPTER_DESC1 desc{};
			if (SUCCEEDED(candidate->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
				if (desc.VendorId == 0x1002) ++amdCounts[{desc.DeviceId, desc.SubSysId}];
				if (desc.VendorId == 0x10de) ++nvidiaNames[gtop::gpu::lower(utf8(desc.Description))];
				if (desc.VendorId == 0x8086) ++intelCount;
			}
			candidate->Release();
		}
		UINT index = 0;
		IDXGIAdapter1 *adapter = nullptr;
		while (factory->EnumAdapters1(index++, &adapter) == S_OK) {
			if (!adapter) continue;
			DXGI_ADAPTER_DESC1 description{};
			if (FAILED(adapter->GetDesc1(&description))) { adapter->Release(); continue; }
			if (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
				adapter->Release();
				continue;
			}

			gtop::GpuInfo info;
			info.name = utf8(description.Description);
			info.vendor = vendorName(description.VendorId);
			info.architecture = gtop::gpu::architecture(info.vendor, info.name, description.DeviceId);
			if (description.VendorId == 0x8086 && gtop::gpu::hd3000(description.DeviceId)) info.name = "Intel HD Graphics 3000";
			info.driver = "DXGI";
			{
				std::ostringstream pci;
				pci << std::hex << std::setw(4) << std::setfill('0')
				    << description.VendorId << ":" << std::setw(4) << description.DeviceId;
				info.pci = pci.str();
			}
			info.technology = "DirectX / DXGI";
			info.processSource = gtop::i18n::tr(
				counters.empty() ? gtop::i18n::Text::SourcePdhPending
				                 : gtop::i18n::Text::SourcePdh);

			const auto usage = usageForAdapter(description.AdapterLuid, counters);
			const bool haveEngineData = !usage.engineBusy.empty();
			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelGpu),
			     haveEngineData ? gtop::fmt::percent(usage.busy) : "N/A",
			     haveEngineData ? usage.busy : -1.0});

			const std::wstring adapterKey = luidKey(description.AdapterLuid);
			info.adapterId = "DXGI:" + utf8(adapterKey);
			const auto legacy = legacyStats_.sample(description.AdapterLuid, adapterKey);
			if (!haveEngineData && legacy.busy >= 0) {
				info.metrics.front().value = gtop::fmt::percent(legacy.busy);
				info.metrics.front().utilization = legacy.busy;
			}
			// PDH can expose process/engine counters while D3DKMT still has
			// useful per-node data. Keep both sources instead of hiding WDDM
			// nodes whenever the aggregate PDH reading is available.
			for (const auto &entry : legacy.engines)
				info.metrics.push_back({"WDDM node " + std::to_string(entry.first),
				                        gtop::fmt::percent(entry.second),
				                        entry.second, true});
			const auto processMemory = reading.processMemoryMiB.find(adapterKey);
			const auto dedicated = reading.memoryMiB.find(adapterKey);
			const auto shared = reading.sharedMemoryMiB.find(adapterKey);
			const double dedicatedTotal = description.DedicatedVideoMemory / 1048576.0;
			const double sharedTotal = description.SharedSystemMemory / 1048576.0;
			const double dedicatedUsed =
				dedicated == reading.memoryMiB.end() ? -1 : dedicated->second;
			const double sharedUsed =
				shared == reading.sharedMemoryMiB.end() ? -1 : shared->second;
			if (dedicatedUsed < 0 && legacy.dedicatedMiB >= 0) info.metrics.push_back({"WDDM local resident", gtop::fmt::mib(legacy.dedicatedMiB)});
			if (sharedUsed < 0 && legacy.apertureMiB >= 0) info.metrics.push_back({"WDDM aperture resident", gtop::fmt::mib(legacy.apertureMiB)});

			struct MemoryRow {
				bool dedicated;
				double used;
				double total;
			};
			std::vector<MemoryRow> memories;
			if (dedicatedUsed >= 0 && dedicatedTotal > 0)
				memories.push_back({true, dedicatedUsed, dedicatedTotal});
			if (sharedUsed >= 0 && sharedTotal > 0)
				memories.push_back({false, sharedUsed, sharedTotal});
			// O maior consumo vem primeiro e recebe o medidor colorido.
			std::stable_sort(memories.begin(), memories.end(),
			                 [](const MemoryRow &left, const MemoryRow &right) {
				                 return left.used > right.used;
			                 });
			bool firstMemory = true;
			for (const auto &memory : memories) {
				info.metrics.push_back(
					{gtop::i18n::tr(memory.dedicated ? gtop::i18n::Text::LabelVram
					                                : gtop::i18n::Text::LabelShared),
					 gtop::fmt::ratio(memory.used, memory.total),
					 gtop::fmt::clampPercent(memory.used * 100.0 / memory.total),
					 !firstMemory});
				firstMemory = false;
			}
			if (memories.empty()) {
				if (dedicatedTotal > 0)
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelDedicated),
					     gtop::fmt::mib(dedicatedTotal)});
				if (sharedTotal > 0)
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelSharedMax),
					     gtop::fmt::mib(sharedTotal)});
			}

			if (description.VendorId == 0x10de) {
				const auto *nvml = nvidiaNames[gtop::gpu::lower(info.name)] == 1 ?
					matchNvml(nvmlDevices, info.name) : nullptr;
				if (nvml) {
					if (nvml->encoderUtilization >= 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelEncoder),
						     gtop::fmt::percent(nvml->encoderUtilization),
						     nvml->encoderUtilization});
					if (nvml->decoderUtilization >= 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelDecoder),
						     gtop::fmt::percent(nvml->decoderUtilization),
						     nvml->decoderUtilization});
					if (!haveEngineData && nvml->gpuUtilization >= 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelGpuNvml),
						     gtop::fmt::percent(nvml->gpuUtilization),
						     nvml->gpuUtilization});
					if (nvml->temperatureC > 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
						     gtop::fmt::celsius(nvml->temperatureC)});
					if (nvml->powerW >= 0) {
						std::string power = gtop::fmt::watts(nvml->powerW);
						if (nvml->powerLimitW > 0)
							power += "/" + gtop::fmt::watts(nvml->powerLimitW);
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelPower), power});
					}
					if (nvml->graphicsClockMHz > 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelClock),
						     gtop::fmt::mhz(nvml->graphicsClockMHz)});
					if (nvml->maxGraphicsClockMHz > 0)
						info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMaxClock), gtop::fmt::mhz(nvml->maxGraphicsClockMHz)});
					if (nvml->maxMemoryClockMHz > 0)
						info.metrics.push_back({"Max mem clock", gtop::fmt::mhz(nvml->maxMemoryClockMHz)});
					if (nvml->memoryClockMHz > 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelMemClock),
						     gtop::fmt::mhz(nvml->memoryClockMHz)});
					if (nvml->memoryUtilization >= 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelMemBus),
						     gtop::fmt::percent(nvml->memoryUtilization),
						     nvml->memoryUtilization});
					if (dedicatedUsed < 0 && nvml->memoryTotalMiB > 0 &&
					    nvml->memoryUsedMiB >= 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelVram),
						     gtop::fmt::ratio(nvml->memoryUsedMiB,
						                      nvml->memoryTotalMiB),
						     gtop::fmt::clampPercent(nvml->memoryUsedMiB * 100.0 /
						                             nvml->memoryTotalMiB)});
					if (nvml->fanPercent >= 0)
						info.metrics.push_back(
							{gtop::i18n::tr(gtop::i18n::Text::LabelFan),
						     gtop::fmt::fixed(nvml->fanPercent, 0) + "%"});
					if (nvml->pcieGeneration > 0 && nvml->pcieWidth > 0)
						info.metrics.push_back(
							{"PCIe", "Gen" + std::to_string(nvml->pcieGeneration) +
							             " x" + std::to_string(nvml->pcieWidth)});
				}
			}

			if (description.VendorId == 0x1002 &&
			    amdCounts[{description.DeviceId, description.SubSysId}] == 1) {
				const auto amd = adl_.read(description.DeviceId, description.SubSysId);
				if (amd.available()) {
					info.driver += " / ADL";
					if (!haveEngineData && amd.busy >= 0) {
						info.metrics.front().value = gtop::fmt::percent(amd.busy);
						info.metrics.front().utilization = amd.busy;
					}
					const auto add = [&](const std::string &label, double value, auto format) {
						if (value >= 0) info.metrics.push_back({label, format(value)});
					};
					const auto mhz = [](double v) { return gtop::fmt::mhz(v); };
					const auto temp = [](double v) { return gtop::fmt::celsius(v); };
					const auto watts = [](double v) { return gtop::fmt::watts(v); };
					add(gtop::i18n::tr(gtop::i18n::Text::LabelClock), amd.clock, mhz);
					add(gtop::i18n::tr(gtop::i18n::Text::LabelMemClock), amd.memoryClock, mhz);
					add(gtop::i18n::tr(gtop::i18n::Text::LabelTemp), amd.temperature, temp);
					add("Hotspot", amd.hotspot, temp);
					add("Board power", amd.boardPower, watts);
					add("ASIC power", amd.asicPower, watts);
					add(gtop::i18n::tr(gtop::i18n::Text::LabelFan), amd.fanRpm,
						[](double v) { return gtop::fmt::fixed(v, 0) + " RPM"; });
					if (amd.memoryBusy >= 0)
						info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemBus),
							gtop::fmt::percent(amd.memoryBusy), amd.memoryBusy});
				}
			}
			if (description.VendorId == 0x8086) {
				const gtop::win::LevelZeroReading *reading =
					info.architecture != "Gen6 / Sandy Bridge" && intelCount == 1 && levelZeroReadings.size() == 1 ? &levelZeroReadings.front() : nullptr;
				if (reading) {
					if (reading->maxClockMHz > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMaxClock), gtop::fmt::mhz(reading->maxClockMHz)});
					if (reading->memoryClockMHz > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelMemClock), gtop::fmt::mhz(reading->memoryClockMHz)});
					if (reading->maxMemoryClockMHz > 0) info.metrics.push_back({"Max mem clock", gtop::fmt::mhz(reading->maxMemoryClockMHz)});
					if (reading->memoryTemperatureC > 0) info.metrics.push_back({"Memory temp", gtop::fmt::celsius(reading->memoryTemperatureC)});
					if (reading->voltageV > 0) info.metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelVoltage), gtop::fmt::fixed(reading->voltageV, 3) + " V"});
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelClock),
					     reading->clockMHz > 0 ? gtop::fmt::mhz(reading->clockMHz)
					                           : "N/A"});
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelTemp),
					     reading->temperatureC > 0
					         ? gtop::fmt::celsius(reading->temperatureC)
					         : "N/A"});
					info.metrics.push_back(
						{gtop::i18n::tr(gtop::i18n::Text::LabelPower),
					     reading->powerW >= 0 ? gtop::fmt::watts(reading->powerW)
					                          : "N/A"});
				}
				if (info.architecture == "Gen6 / Sandy Bridge")
					info.notes.push_back("Legacy Intel WDDM: Level Zero unsupported; live counters depend on the installed driver.");
				else if (!reading || (reading->clockMHz <= 0 && reading->temperatureC <= 0 &&
				                 reading->powerW < 0))
					info.notes.push_back(
						gtop::i18n::tr(gtop::i18n::Text::NoteIntelTelemetryUnavailable));
			}

			info.metrics.push_back(
				{gtop::i18n::tr(gtop::i18n::Text::LabelProcesses),
			     std::to_string(usage.perProcess.size())});

			std::vector<std::pair<std::string, double>> engineRows;
			for (const auto &[engine, busy] : usage.engineBusy) {
				const std::string label = engineLabel(utf8(engine));
				const bool media = label == "Decode" || label == "Encode";
				if (busy < 0.05 && !media && label != "3D") continue;
				engineRows.emplace_back(label, busy);
			}
			std::sort(engineRows.begin(), engineRows.end(),
			          [](const auto &left, const auto &right) {
				          const int leftPriority = enginePriority(left.first);
				          const int rightPriority = enginePriority(right.first);
				          if (leftPriority != rightPriority)
					          return leftPriority < rightPriority;
				          return left.second > right.second;
			          });
			if (!engineRows.empty()) {
				gtop::Table table;
				table.title = gtop::i18n::tr(gtop::i18n::Text::Engines);
				table.headers = {gtop::i18n::tr(gtop::i18n::Text::Engine),
				                 gtop::i18n::tr(gtop::i18n::Text::Busy),
				                 gtop::i18n::tr(gtop::i18n::Text::Engine),
				                 gtop::i18n::tr(gtop::i18n::Text::Busy)};
				for (size_t i = 0; i < engineRows.size(); i += 2) {
					std::vector<std::string> row = {
						engineRows[i].first, gtop::fmt::percent(engineRows[i].second)};
					if (i + 1 < engineRows.size()) {
						row.push_back(engineRows[i + 1].first);
						row.push_back(gtop::fmt::percent(engineRows[i + 1].second));
					} else {
						row.push_back("");
						row.push_back("");
					}
					table.rows.push_back(std::move(row));
				}
				info.tables.push_back(std::move(table));
			}

			std::vector<std::pair<DWORD, double>> sorted(usage.perProcess.begin(),
			                                            usage.perProcess.end());
			std::sort(sorted.begin(), sorted.end(),
			          [](const auto &left, const auto &right) {
				          return left.second > right.second;
			          });
			// Evita uma tabela dominada por clientes ociosos.
			std::vector<std::pair<DWORD, double>> visible;
			for (const auto &entry : sorted)
				if (entry.second >= 0.05) visible.push_back(entry);
			if (visible.empty())
				visible.assign(sorted.begin(),
				               sorted.begin() + std::min<size_t>(8, sorted.size()));

			size_t rank = 0;
			const DWORD self = GetCurrentProcessId();
			for (const auto &[pid, percent] : visible) {
				if (pid == self) continue;
				gtop::ProcessRow row;
				row.pid = std::to_string(pid);
				const auto name = names.find(pid);
				row.name = name == names.end() ? "?" : utf8(name->second);
				row.gpu = gtop::fmt::percent(percent);
				row.usage = percent;
				const auto engines = usage.engines.find(pid);
				const std::string hardwareEngines =
				    engines == usage.engines.end() ? "" : engines->second;
				if (rank < 16) {
					HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION |
					                                 PROCESS_VM_READ,
					                             FALSE, pid);
					if (process) {
						row.api = apiModules(process);
						CloseHandle(process);
					}
				}
				if (row.api.empty()) row.api = "N/A";
				row.api = gtop::api::canonicalList(row.api);
				row.engines = hardwareEngines.empty() || hardwareEngines == "N/A"
				                  ? gtop::api::enginesForApi(row.api)
				                  : hardwareEngines;
				const auto adapterProcesses =
					processMemory == reading.processMemoryMiB.end()
						? nullptr
						: &processMemory->second;
				const auto memoryUsed =
					adapterProcesses ? adapterProcesses->find(pid)
					                 : decltype(adapterProcesses->find(pid)){};
				row.memory = adapterProcesses && memoryUsed != adapterProcesses->end()
				                 ? gtop::fmt::mib(memoryUsed->second)
				                 : "N/A";
				info.processes.push_back(std::move(row));
				++rank;
			}

			// Native vendor readings take precedence over generic WDDM data.
			const auto hasMetric = [&](const std::string &label) {
				return std::any_of(info.metrics.begin(), info.metrics.end(), [&](const gtop::Metric &m) {
					return m.label == label && m.value != "N/A";
				});
			};
			const auto fallback = [&](const std::string &label, double value, auto format) {
				if (value <= 0 || hasMetric(label)) return;
				const auto existing = std::find_if(info.metrics.begin(), info.metrics.end(), [&](const gtop::Metric &m) { return m.label == label; });
				if (existing != info.metrics.end()) existing->value = format(value);
				else info.metrics.push_back({label, format(value)});
			};
			fallback(gtop::i18n::tr(gtop::i18n::Text::LabelTemp), legacy.temperature, [](double v){return gtop::fmt::celsius(v);});
			fallback(gtop::i18n::tr(gtop::i18n::Text::LabelFan), legacy.fanRpm, [](double v){return gtop::fmt::fixed(v,0) + " RPM";});
			fallback(gtop::i18n::tr(gtop::i18n::Text::LabelMemClock), legacy.memoryClock, [](double v){return gtop::fmt::mhz(v);});
			fallback("Max mem clock", legacy.maxMemoryClock, [](double v){return gtop::fmt::mhz(v);});
			// Per-node clocks are additional detail, not a fallback for the
			// adapter-wide clock. Report them alongside vendor/global clocks.
			for (const auto &entry : legacy.nodeClocks) {
				const auto current = entry.second.first > 0 ? gtop::fmt::mhz(entry.second.first) : "N/A";
				const auto maximum = entry.second.second > 0 ? gtop::fmt::mhz(entry.second.second) : "N/A";
				info.metrics.push_back({"Node " + std::to_string(entry.first) + " clock", current + " / " + maximum});
			}
			sample.gpus.push_back(std::move(info));
			adapter->Release();
		}
		factory->Release();
		if (sample.gpus.empty())
			sample.messages.push_back(gtop::i18n::tr(gtop::i18n::Text::MessageNoDxgi));
		return sample;
	}

private:
	GpuPdhQuery pdh_;
	gtop::win::LevelZeroQuery levelZero_;
	gtop::win::AdlQuery adl_;
	gtop::win::LegacyStats legacyStats_;
};

} // namespace

std::unique_ptr<gtop::GpuProvider> gtop::createPlatformProvider() {
	return std::make_unique<WindowsProvider>();
}
