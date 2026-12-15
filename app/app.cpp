#include "app/app.hpp"
#include "core/opencl_inventory.hpp"

#include "core/i18n.hpp"
#include "core/provider.hpp"
#include "tui/renderer.hpp"
#include "tui/terminal.hpp"
#include "tui/theme.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

namespace gtop::app {
namespace {

std::string localTime(const char *format) {
	const std::time_t now = std::time(nullptr);
	std::tm value{};
#ifdef _WIN32
	if (localtime_s(&value, &now) != 0) return {};
#else
	if (localtime_r(&now, &value) == nullptr) return {};
#endif
	std::ostringstream out;
	out << std::put_time(&value, format);
	return out.str();
}

bool colorEnabled(const Options &options) {
	if (options.noColor) return false;
	if (options.forceColor) return true;
	if (!term::stdoutTty()) return false;
	if (std::getenv("NO_COLOR") != nullptr) return false;
	const char *term = std::getenv("TERM");
	if (term && std::string(term) == "dumb") return false;
	return true;
}

} // namespace

int run(const Options &options) {
	const term::CodePageGuard codePage;
	(void)codePage;
	auto provider = createPlatformProvider();
	if (!provider) {
		std::cerr << i18n::tr(i18n::Text::MessageNoProvider) << "\n";
		return 1;
	}

	const bool outputTty = term::stdoutTty();
	const bool inputTty = term::stdinTty();
	const bool interactive = !options.once && outputTty && inputTty;
	const bool dashboard = interactive && !options.noClear;
	const bool unicode = !options.ascii && term::unicodeSupported();
	const theme::Theme palette(colorEnabled(options), unicode);
	term::enableAnsiOutput();

	const auto started = std::chrono::steady_clock::now();
	int intervalMs = options.intervalMs;
	const int frames = options.frames;
	bool paused = false;
	bool showHelp = false;
	bool forceSample = false;
	bool dirty = true;
	unsigned long long sampleNumber = 0;
	std::string notice;
	size_t selectedGpu = 0;
	size_t selectedProcess = 0;
	bool processSelected = true;

	auto viewport = [&] {
		term::Size size = term::size();
		if (!dashboard) {
			if (const char *columns = std::getenv("COLUMNS")) {
				const int value = std::atoi(columns);
				if (value > 0) size.columns = value;
			}
			size.rows = 100000;
		}
		return size;
	};

	const auto initial = viewport();
	tui::Renderer renderer(initial.columns, initial.rows, palette, dashboard);

	const auto openclDevices = gpu::discoverOpenCl();
	const auto collectSample = [&] {
		auto value = provider->sample();
		gpu::integrateOpenCl(value, openclDevices);
		return value;
	};
	Sample sample = collectSample();
	++sampleNumber;
	renderer.observe(sample);

	auto clampSelection = [&] {
		if (sample.gpus.empty()) {
			selectedGpu = 0;
			selectedProcess = 0;
			return;
		}
		if (selectedGpu >= sample.gpus.size()) selectedGpu = sample.gpus.size() - 1;
		const size_t count = sample.gpus[selectedGpu].processes.size();
		if (count == 0)
			selectedProcess = 0;
		else if (selectedProcess >= count)
			selectedProcess = count - 1;
	};
	clampSelection();

	auto processCount = [&]() -> size_t {
		return sample.gpus.empty() ? 0 : sample.gpus[selectedGpu].processes.size();
	};
	auto switchGpu = [&](int direction) {
		if (sample.gpus.empty()) return;
		const int count = static_cast<int>(sample.gpus.size());
		int next = (static_cast<int>(selectedGpu) + direction) % count;
		if (next < 0) next += count;
		selectedGpu = static_cast<size_t>(next);
		selectedProcess = 0;
		dirty = true;
	};
	auto moveProcess = [&](int delta, bool wrap) {
		const size_t count = processCount();
		if (count == 0) return;
		long long next = static_cast<long long>(selectedProcess) + delta;
		if (wrap) {
			next %= static_cast<long long>(count);
			if (next < 0) next += static_cast<long long>(count);
		} else {
			next = std::clamp<long long>(next, 0,
			                            static_cast<long long>(count) - 1);
		}
		selectedProcess = static_cast<size_t>(next);
		dirty = true;
	};

	int lastColumns = -1;
	int lastRows = -1;
	auto draw = [&] {
		const auto size = viewport();
		renderer.resize(size.columns, dashboard ? size.rows : 100000);
		tui::ViewState view;
		view.date = localTime("%Y-%m-%d");
		view.clock = localTime("%H:%M:%S");
		view.uptimeSeconds =
			std::chrono::duration<double>(std::chrono::steady_clock::now() - started)
				.count();
		view.intervalMs = intervalMs;
		view.paused = paused;
		view.showHelp = showHelp;
		view.notice = notice;
		view.sampleNumber = sampleNumber;
		view.selectedGpu = selectedGpu;
		view.selectedProcess = selectedProcess;
		view.processSelected = processSelected;
		const std::string frame = renderer.render(sample, view);
		if (options.once) {
			std::cout << frame << "\n";
		} else if (!interactive || options.noClear) {
			std::cout << frame << "\n";
		} else if (!options.noAltScreen) {
			// Ao redimensionar, limpa antes: o terminal pode reflowar o quadro
			// anterior e deixar sobras fora da área sobrescrita.
			const bool resized = size.columns != lastColumns || size.rows != lastRows;
			std::cout << (resized ? "\033[2J" : "") << "\033[H" << frame << "\033[J";
		} else {
			std::cout << "\033[2J\033[H" << frame;
		}
		lastColumns = size.columns;
		lastRows = size.rows;
		std::cout << std::flush;
	};

	if (options.once) {
		draw();
		return 0;
	}

	std::unique_ptr<term::Session> session;
	if (interactive)
		session = std::make_unique<term::Session>(!options.noAltScreen &&
		                                         !options.noClear);

	auto nextSample = std::chrono::steady_clock::now() +
	                  std::chrono::milliseconds(intervalMs);
	bool done = false;

	while (!done) {
		const auto now = std::chrono::steady_clock::now();
		if (forceSample || (!paused && now >= nextSample)) {
			// Preserve identity rather than row position when providers reorder adapters/processes.
			std::string gpuPci, gpuName, gpuVendor, gpuId, pid;
			if (selectedGpu < sample.gpus.size()) {
				const auto &gpu = sample.gpus[selectedGpu];
				gpuId = gpu.adapterId;
				gpuPci = gpu.pci;
				gpuName = gpu.name;
				gpuVendor = gpu.vendor;
				if (selectedProcess < gpu.processes.size())
					pid = gpu.processes[selectedProcess].pid;
			}
			sample = collectSample();
			const auto match = std::find_if(sample.gpus.begin(), sample.gpus.end(),
				[&](const GpuInfo &gpu) {
					if (!gpuId.empty()) return gpu.adapterId == gpuId;
					return gpu.name == gpuName && gpu.vendor == gpuVendor &&
					       gpu.pci == gpuPci;
				});
			if (match != sample.gpus.end()) {
				selectedGpu = static_cast<size_t>(match - sample.gpus.begin());
				if (!pid.empty()) {
					const auto process = std::find_if(match->processes.begin(), match->processes.end(),
						[&](const ProcessRow &row) { return row.pid == pid; });
					selectedProcess = process == match->processes.end() ? 0 :
						static_cast<size_t>(process - match->processes.begin());
				}
			} else {
				selectedProcess = 0;
			}
			renderer.observe(sample);
			++sampleNumber;
			clampSelection();
			forceSample = false;
			dirty = true;
			nextSample = std::chrono::steady_clock::now() + std::chrono::milliseconds(intervalMs);
		}

		if (dashboard) {
			const auto current = viewport();
			if (current.columns != lastColumns || current.rows != lastRows) dirty = true;
		}
		if (dirty) {
			draw();
			dirty = false;
		}

		if (!std::cout || (frames > 0 && sampleNumber >= static_cast<unsigned long long>(frames))) break;

		int waitMs = 250;
		if (!paused) {
			const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
				nextSample - std::chrono::steady_clock::now());
			waitMs = static_cast<int>(
				std::clamp<long long>(remaining.count(), 1, intervalMs));
		}

		term::Key key = term::Key::None;
		if (session) {
			key = session->poll(std::min(waitMs, 250));
		} else {
			std::this_thread::sleep_for(std::chrono::milliseconds(waitMs));
		}

		switch (key) {
		case term::Key::Quit:
			done = true;
			break;
		case term::Key::Refresh:
			forceSample = true;
			paused = false;
			notice.clear();
			break;
		case term::Key::Faster:
			intervalMs = std::max(100, intervalMs - 100);
			nextSample = std::chrono::steady_clock::now();
			dirty = true;
			break;
		case term::Key::Slower:
			intervalMs = std::min(60000, intervalMs + 100);
			nextSample = std::chrono::steady_clock::now() +
			             std::chrono::milliseconds(intervalMs);
			dirty = true;
			break;
		case term::Key::Pause:
			paused = !paused;
			if (!paused) nextSample = std::chrono::steady_clock::now();
			dirty = true;
			break;
		case term::Key::Help:
			showHelp = !showHelp;
			dirty = true;
			break;
		case term::Key::Enter:
			processSelected = true;
			dirty = true;
			break;
		case term::Key::Escape:
			processSelected = false;
			dirty = true;
			break;
		case term::Key::Resize:
			dirty = true;
			break;
		case term::Key::Tab:
		case term::Key::Right:
			switchGpu(1);
			break;
		case term::Key::BackTab:
		case term::Key::Left:
			switchGpu(-1);
			break;
		case term::Key::Up:
			moveProcess(-1, true);
			break;
		case term::Key::Down:
			moveProcess(1, true);
			break;
		case term::Key::PageUp:
			moveProcess(-10, false);
			break;
		case term::Key::PageDown:
			moveProcess(10, false);
			break;
		case term::Key::Home:
			selectedProcess = 0;
			dirty = true;
			break;
		case term::Key::End:
			if (processCount() > 0) {
				selectedProcess = processCount() - 1;
				dirty = true;
			}
			break;
		case term::Key::Unknown:
		case term::Key::None:
			break;
		}
	}

	return 0;
}

} // namespace gtop::app
