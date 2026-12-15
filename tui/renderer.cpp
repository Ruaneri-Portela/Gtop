#include "tui/renderer.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"
#include "tui/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <set>
#include <utility>
#include <vector>

namespace gtop::tui {
namespace {

using Lines = std::vector<std::string>;

std::string historyKey(const GpuInfo &gpu) {
	return gpu.adapterId.empty() ? gpu.vendor + "\x1f" + gpu.name + "\x1f" + gpu.pci : gpu.adapterId;
}

struct Seg {
	std::string text;
	theme::Role role = theme::Role::Value;
};
using SegLine = std::vector<Seg>;

std::string renderSegments(const theme::Theme &palette, const SegLine &segments,
                           int width) {
	std::string result;
	int used = 0;
	for (const auto &seg : segments) {
		if (used >= width) break;
		const std::string value =
			text::truncate(seg.text, width - used, palette.unicode());
		if (value.empty()) continue;
		result += palette.paint(seg.role, value);
		used += text::displayWidth(value);
	}
	if (used < width) result += std::string(static_cast<size_t>(width - used), ' ');
	return result;
}

std::string contentRow(const theme::Theme &palette, const SegLine &segments,
                       int inner) {
	const char *edge = palette.unicode() ? "\xE2\x94\x82" : "|";
	return palette.paint(theme::Role::Border, edge) +
	       renderSegments(palette, segments, inner) +
	       palette.paint(theme::Role::Border, edge);
}

std::string titleBar(const theme::Theme &palette, std::string left,
                     std::string right, int width) {
	const bool unicode = palette.unicode();
	const std::string horizontal = unicode ? "\xE2\x94\x80" : "-";
	const int inner = width - 2;
	left = text::sanitize(left);
	right = text::sanitize(right);
	if (text::displayWidth(left) + text::displayWidth(right) + 4 > inner) {
		const int leftMax = std::max(0, inner - text::displayWidth(right) - 4);
		left = text::truncate(left, leftMax, unicode);
	}
	if (text::displayWidth(left) + text::displayWidth(right) + 4 > inner) {
		const int rightMax = std::max(0, inner - text::displayWidth(left) - 4);
		right = text::truncate(right, rightMax, unicode);
	}
	int fill = inner - text::displayWidth(left) - text::displayWidth(right) - 2;
	if (fill < 0) fill = 0;
	std::string result = palette.paint(theme::Role::Border, unicode ? "\xE2\x95\xAD" : "+");
	result += palette.paint(theme::Role::Border, horizontal);
	result += palette.paint(theme::Role::Accent, left);
	result += palette.paint(theme::Role::Border, text::repeat(horizontal, fill));
	result += palette.paint(theme::Role::Muted, right);
	result += palette.paint(theme::Role::Border,
	                        horizontal + (unicode ? "\xE2\x95\xAE" : "+"));
	return result;
}

std::string bottomBorder(const theme::Theme &palette, int width) {
	const bool unicode = palette.unicode();
	const std::string horizontal = unicode ? "\xE2\x94\x80" : "-";
	return palette.paint(
		theme::Role::Border,
		(unicode ? "\xE2\x95\xB0" : "+") +
			text::repeat(horizontal, std::max(0, width - 2)) +
			(unicode ? "\xE2\x95\xAF" : "+"));
}

Lines panel(const theme::Theme &palette, const std::string &left,
            const std::string &right, const std::vector<SegLine> &content,
            int width) {
	Lines lines;
	lines.push_back(titleBar(palette, left, right, width));
	for (const auto &line : content)
		lines.push_back(contentRow(palette, line, width - 2));
	lines.push_back(bottomBorder(palette, width));
	return lines;
}

// Junta duas colunas já renderizadas, completando a mais curta com espaços.
Lines mergeColumns(const Lines &left, const Lines &right, int leftWidth, int gap,
                   int rightWidth) {
	const size_t rows = std::max(left.size(), right.size());
	const std::string leftBlank(static_cast<size_t>(leftWidth), ' ');
	const std::string rightBlank(static_cast<size_t>(rightWidth), ' ');
	const std::string separator(static_cast<size_t>(gap), ' ');
	Lines result;
	result.reserve(rows);
	for (size_t i = 0; i < rows; ++i) {
		const std::string &leftLine = i < left.size() ? left[i] : leftBlank;
		const std::string &rightLine = i < right.size() ? right[i] : rightBlank;
		result.push_back((leftLine.empty() ? leftBlank : leftLine) + separator +
		                 (rightLine.empty() ? rightBlank : rightLine));
	}
	return result;
}

std::string duration(double seconds) {
	const long long total = std::max(0LL, static_cast<long long>(seconds));
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "%02lld:%02lld:%02lld", total / 3600,
	              (total / 60) % 60, total % 60);
	return buffer;
}

std::string headerLine(const theme::Theme &palette, const Sample &sample,
                       const ViewState &view, int width) {
	const bool unicode = palette.unicode();
	const std::string chip = " GTOP ";
	const std::string subtitle = width < 38 ? " GPU " : " GPU Monitor ";
	std::string right = sample.platform.empty() ? "N/A" : sample.platform;
	std::string clock;
	if (!view.date.empty()) clock += view.date + " ";
	clock += view.clock;
	if (!clock.empty()) right += "  " + clock;
	const int fixed = text::displayWidth(chip) + text::displayWidth(subtitle);
	right = text::truncate(right, std::max(0, width - fixed - 1), unicode);
	const int gap =
		std::max(0, width - fixed - text::displayWidth(right));
	return palette.paint(theme::Role::Chip, chip) +
	       palette.paint(theme::Role::Title, subtitle) +
	       std::string(static_cast<size_t>(gap), ' ') +
	       palette.paint(theme::Role::Muted, right);
}

std::string overviewLine(const theme::Theme &palette, const Sample &sample,
                         const ViewState &view, int width) {
	const bool unicode = palette.unicode();
	const std::string separator = unicode ? " \xC2\xB7 " : " | ";
	const std::string device = sample.gpus.empty() ? "GPU 0" :
		"GPU " + std::to_string(std::min(view.selectedGpu, sample.gpus.size() - 1) + 1) +
		"/" + std::to_string(sample.gpus.size());
	SegLine items{{device, theme::Role::Accent},
	              {separator, theme::Role::Border},
	              {view.paused ? i18n::tr(i18n::Text::Paused) :
	                  std::to_string(view.intervalMs) + " ms",
	               view.paused ? theme::Role::Warn : theme::Role::Value}};
	if (!sample.gpus.empty()) {
		const auto &gpu = sample.gpus[std::min(view.selectedGpu, sample.gpus.size() - 1)];
		items.push_back({separator, theme::Role::Border});
		items.push_back({std::to_string(gpu.processes.size()) + " " +
			i18n::tr(i18n::Text::LabelProcesses), theme::Role::Value});
	}
	for (const auto &metric : sample.system) {
		const std::string detail = metric.label + " " + metric.value;
		int used = 0;
		for (const auto &item : items) used += text::displayWidth(item.text);
		if (used + text::displayWidth(separator) + text::displayWidth(detail) > width)
			break;
		items.push_back({separator, theme::Role::Border});
		items.push_back({detail, theme::Role::Muted});
	}
	return renderSegments(palette, items, width);
}

std::string footerLine(const theme::Theme &palette, const ViewState &view,
                       int width, bool interactive) {
	std::string left =
		interactive
			? i18n::tr(width < 100 ? i18n::Text::FooterKeysCompact
			                      : i18n::Text::FooterKeys)
			: "GTOP";
	std::string right =
		std::string(i18n::tr(i18n::Text::Sample)) + " " +
		std::to_string(view.sampleNumber) + "  \xC2\xB7  " +
		std::to_string(view.intervalMs) + "ms";
	if (view.paused)
		right += std::string("  \xC2\xB7  ") + i18n::tr(i18n::Text::Paused);
	right += std::string("  \xC2\xB7  ") + i18n::tr(i18n::Text::Uptime) + " " +
	         duration(view.uptimeSeconds);
	int leftWidth = text::displayWidth(left);
	if (leftWidth >= width) {
		left = text::truncate(left, width, palette.unicode());
		leftWidth = text::displayWidth(left);
	}
	if (leftWidth + text::displayWidth(right) + 1 > width)
		right = text::truncate(right, std::max(0, width - leftWidth - 1),
		                      palette.unicode());
	const int gap = std::max(0, width - leftWidth - text::displayWidth(right));
	return palette.paint(theme::Role::Muted, left) +
	       std::string(static_cast<size_t>(gap), ' ') +
	       palette.paint(theme::Role::Accent, right);
}

SegLine metricGaugeLine(const Metric &metric, int inner, bool unicode) {
	const int labelWidth = std::min(13, std::max(6, inner / 4));
	const int valueWidth =
		std::min(16, std::max(4, inner - labelWidth - 3));
	const std::string label =
		text::padRight(text::truncate(metric.label, labelWidth, unicode), labelWidth);
	const std::string value = text::padRight(
		text::truncate(metric.value, valueWidth, unicode), valueWidth);
	SegLine line{{label, theme::Role::Label},
	             {" ", theme::Role::Value},
	             {value, theme::Role::Value}};
	const int gaugeWidth = std::min(64, inner - labelWidth - valueWidth - 2);
	if (gaugeWidth >= 4) {
		line.push_back({" ", theme::Role::Value});
		line.push_back({text::gauge(metric.utilization, gaugeWidth, unicode),
		                metric.secondary ? theme::Role::Muted
		                                 : theme::level(metric.utilization)});
	}
	return line;
}

void appendMetricGrid(std::vector<SegLine> &content,
                      const std::vector<const Metric *> &metrics, int inner,
                      bool unicode) {
	if (metrics.empty()) return;
	const int columns = std::clamp(inner / 28, 1, 3);
	const int gap = 2;
	const int cell = (inner - (columns - 1) * gap) / columns;
	for (size_t i = 0; i < metrics.size(); i += static_cast<size_t>(columns)) {
		SegLine line;
		for (int column = 0; column < columns; ++column) {
			const size_t index = i + static_cast<size_t>(column);
			if (index >= metrics.size()) break;
			const Metric &metric = *metrics[index];
			const int labelWidth = std::clamp(cell / 3, 4, 12);
			const std::string label = text::padRight(
				text::truncate(metric.label, labelWidth, unicode), labelWidth);
			const int valueWidth = cell - labelWidth - 1;
			const std::string value =
				valueWidth > 0 ? text::truncate(metric.value, valueWidth, unicode) : "";
			line.push_back({label, theme::Role::Label});
			int used = labelWidth;
			if (!value.empty()) {
				line.push_back({" ", theme::Role::Value});
				line.push_back({text::padRight(value, valueWidth), theme::Role::Value});
				used += 1 + valueWidth;
			}
			const bool hasNext =
				column + 1 < columns && index + 1 < metrics.size();
			if (hasNext)
				line.push_back(
					{std::string(static_cast<size_t>(std::max(0, cell - used + gap)), ' '),
					 theme::Role::Value});
			else if (used < cell)
				line.push_back(
					{std::string(static_cast<size_t>(cell - used), ' '),
					 theme::Role::Value});
		}
		content.push_back(line);
	}
}

theme::Role roleForCell(const std::string &value) {
	if (value.empty() || value == "N/A") return theme::Role::Muted;
	if (value.front() == '+') return theme::Role::Muted;
	if (value.back() == '%') {
		const double percent = fmt::parsePercent(value);
		if (percent >= 0) return theme::level(percent);
	}
	return theme::Role::Value;
}

void appendTable(std::vector<SegLine> &content, const Table &table, int inner,
                 bool unicode) {
	content.push_back({});
	content.push_back({{table.title, theme::Role::Section}});
	if (!table.note.empty()) content.push_back({{table.note, theme::Role::Muted}});
	if (table.headers.empty() || table.rows.empty()) return;

	const size_t columns = table.headers.size();
	std::vector<int> widths(columns, 0);
	for (size_t column = 0; column < columns; ++column)
		widths[column] = text::displayWidth(table.headers[column]);
	for (const auto &row : table.rows)
		for (size_t column = 0; column < columns && column < row.size(); ++column)
			widths[column] = std::max(widths[column], text::displayWidth(row[column]));
	for (auto &width : widths) width = std::min(width, 24);

	int total = static_cast<int>(columns) - 1;
	for (const int width : widths) total += width;
	while (total > inner) {
		auto widest = std::max_element(widths.begin(), widths.end());
		if (widest == widths.end() || *widest <= 4) break;
		--*widest;
		--total;
	}

	auto emit = [&](const std::vector<std::string> &row, bool header) {
		SegLine line;
		for (size_t column = 0; column < columns; ++column) {
			const std::string cell = text::truncate(
				column < row.size() ? row[column] : "", widths[column], unicode);
			line.push_back({text::padRight(cell, widths[column]),
			                header ? theme::Role::Label : roleForCell(cell)});
			if (column + 1 < columns) line.push_back({" ", theme::Role::Muted});
		}
		content.push_back(line);
	};
	emit(table.headers, true);
	for (const auto &row : table.rows) emit(row, false);
}

void appendProcesses(std::vector<SegLine> &content, const GpuInfo &gpu,
                     int inner, int limit, bool unicode, bool selectedGpu,
                     size_t selectedProcess) {
	content.push_back({});
	SegLine title{{i18n::tr(i18n::Text::Processes), theme::Role::Section}};
	if (!gpu.processSource.empty()) {
		title.push_back({" \xC2\xB7 ", theme::Role::Muted});
		title.push_back({gpu.processSource, theme::Role::Muted});
	}
	content.push_back(title);
	if (gpu.processes.empty()) {
		content.push_back({{i18n::tr(i18n::Text::NoClients), theme::Role::Muted}});
		return;
	}

	const int total = static_cast<int>(gpu.processes.size());
	const int window = std::max(1, std::min(limit, total));
	const int focus = selectedGpu
	                      ? static_cast<int>(std::min(selectedProcess,
	                                                 static_cast<size_t>(total - 1)))
	                      : 0;
	const int start =
		selectedGpu && focus >= window ? focus - window + 1 : 0;
	const int above = start;
	const int below = total - (start + window);
	if (above > 0)
		content.push_back(
			{{i18n::tr(i18n::Text::MoreProcessesAbove, {std::to_string(above)}),
		      theme::Role::Muted}});

	bool api = inner >= 60;
	bool engines = inner >= 92;
	bool memory = inner >= 78;
	const int pidWidth = 7;
	const int gpuWidth = 7;
	const int memoryWidth = 9;
	auto widest = [&](auto getter) {
		int width = 0;
		for (const auto &process : gpu.processes)
			width = std::max(width, text::displayWidth(getter(process)));
		return width;
	};
	int apiWidth = std::clamp(widest([](const gtop::ProcessRow &p) { return p.api; }), 8, 22);
	int enginesWidth =
		std::clamp(widest([](const gtop::ProcessRow &p) { return p.engines; }), 7, 18);
	auto fixedWidth = [&] {
		int width = pidWidth + gpuWidth + 1;
		if (api) width += apiWidth + 1;
		if (engines) width += enginesWidth + 1;
		if (memory) width += memoryWidth + 1;
		width += 1; // espaço antes do nome
		return width;
	};
	while (fixedWidth() + 12 > inner) {
		if (engines) engines = false;
		else if (memory) memory = false;
		else if (api) api = false;
		else break;
	}
	const int nameMax =
		std::max(12, widest([](const gtop::ProcessRow &p) { return p.name; }));
	const int nameWidth =
		std::min(nameMax, std::max(6, inner - fixedWidth()));

	SegLine header;
	header.push_back({text::padLeft("PID", pidWidth), theme::Role::Label});
	header.push_back({" ", theme::Role::Muted});
	header.push_back({text::padLeft("GPU%", gpuWidth), theme::Role::Label});
	if (api) {
		header.push_back({" ", theme::Role::Muted});
		header.push_back({text::padRight("API", apiWidth), theme::Role::Label});
	}
	if (engines) {
		header.push_back({" ", theme::Role::Muted});
		header.push_back({text::padRight("ENGINES", enginesWidth), theme::Role::Label});
	}
	if (memory) {
		header.push_back({" ", theme::Role::Muted});
		header.push_back({text::padRight("MEM", memoryWidth), theme::Role::Label});
	}
	header.push_back({" ", theme::Role::Muted});
	header.push_back({text::padRight("NAME", nameWidth), theme::Role::Label});
	content.push_back(header);

	for (int offset = 0; offset < window; ++offset) {
		const int index = start + offset;
		const auto &process = gpu.processes[static_cast<size_t>(index)];
		const bool selected = selectedGpu && index == focus;
		const auto role = [&](theme::Role normal) {
			return selected ? theme::Role::Selected : normal;
		};
		SegLine row;
		row.push_back({text::padLeft(text::truncate(process.pid, pidWidth, unicode),
		                             pidWidth),
		               role(theme::Role::Value)});
		row.push_back({" ", role(theme::Role::Muted)});
		row.push_back({text::padLeft(text::truncate(process.gpu, gpuWidth, unicode),
		                             gpuWidth),
		               role(theme::level(process.usage))});
		if (api) {
			row.push_back({" ", role(theme::Role::Muted)});
			row.push_back({text::padRight(text::truncate(process.api, apiWidth, unicode),
			                              apiWidth),
			               role(process.api.empty() || process.api == "N/A"
			                        ? theme::Role::Muted
			                        : theme::Role::Value)});
		}
		if (engines) {
			row.push_back({" ", role(theme::Role::Muted)});
			row.push_back(
				{text::padRight(text::truncate(process.engines, enginesWidth, unicode),
				                enginesWidth),
				 role(theme::Role::Muted)});
		}
		if (memory) {
			row.push_back({" ", role(theme::Role::Muted)});
			row.push_back({text::padRight(text::truncate(process.memory, memoryWidth, unicode),
			                              memoryWidth),
			               role(theme::Role::Value)});
		}
		row.push_back({" ", role(theme::Role::Muted)});
		row.push_back({text::truncate(process.name.empty() ? "?" : process.name,
		                              nameWidth, unicode),
		               role(theme::Role::Value)});
		content.push_back(row);
	}
	if (below > 0) {
		content.push_back(
			{{i18n::tr(i18n::Text::MoreProcesses, {std::to_string(below)}),
		      theme::Role::Muted}});
	}
}

void appendWrapped(std::vector<SegLine> &content, const std::string &value,
                   theme::Role role, int inner, bool unicode,
                   const std::string &prefix = "") {
	for (const auto &line : text::wrap(value, std::max(4, inner - 2))) {
		content.push_back({{prefix + line, role}});
	}
}

} // namespace

Renderer::Renderer(int width, int height, theme::Theme palette, bool interactive)
	: width_(std::max(20, width)), height_(std::max(5, height)),
	  theme_(std::move(palette)), interactive_(interactive) {}

void Renderer::resize(int width, int height) {
	width_ = std::max(20, width);
	height_ = std::max(5, height);
}

void Renderer::observe(const Sample &sample) {
	std::set<std::string> active;
	for (const auto &gpu : sample.gpus) {
		const auto key = historyKey(gpu);
		active.insert(key);
		const Metric *busy = nullptr;
		for (const auto label : {i18n::Text::LabelGpu, i18n::Text::LabelDevice,
		                         i18n::Text::LabelGpuNvml}) {
			for (const auto &metric : gpu.metrics) {
				if (metric.label == i18n::tr(label) &&
				    std::isfinite(metric.utilization) && metric.utilization >= 0) {
					busy = &metric;
					break;
				}
			}
			if (busy) break;
		}
		auto &values = history_[key];
		values.push_back(busy ? std::clamp(busy->utilization, 0.0, 100.0) : -1.0);
		while (values.size() > 60) values.pop_front();
	}
	for (auto it = history_.begin(); it != history_.end();) {
		if (active.count(it->first) == 0) it = history_.erase(it);
		else ++it;
	}
}

std::vector<std::string> Renderer::gpuPanel(const GpuInfo &gpu, size_t index,
                                           const ViewState &view,
                                           int processLimit, int width) const {
	const bool unicode = theme_.unicode();
	const int inner = width - 2;
	std::vector<SegLine> content;

	SegLine subtitle;
	bool first = true;
	auto addPart = [&](const std::string &value, theme::Role role) {
		if (value.empty()) return;
		if (!first) subtitle.push_back({" \xC2\xB7 ", theme::Role::Muted});
		subtitle.push_back({value, role});
		first = false;
	};
	addPart(gpu.vendor, theme::Role::Value);
	addPart(gpu.architecture, theme::Role::Accent);
	addPart(gpu.driver, theme::Role::Value);
	if (!gpu.pci.empty() && gpu.pci != "N/A" && gpu.pci != "[N/A]" &&
	    (gpu.pci.find(':') != std::string::npos ||
	     gpu.pci.find('.') != std::string::npos))
		addPart("Bus " + gpu.pci, theme::Role::Muted);
	addPart(gpu.technology, theme::Role::Accent);
	if (!subtitle.empty()) content.push_back(subtitle);
	content.push_back({});

	for (const auto &metric : gpu.metrics)
		if (std::isfinite(metric.utilization) && metric.utilization >= 0)
			content.push_back(metricGaugeLine(metric, inner, unicode));

	std::vector<const Metric *> plainMetrics;
	for (const auto &metric : gpu.metrics)
		if (!std::isfinite(metric.utilization) || metric.utilization < 0) plainMetrics.push_back(&metric);
	appendMetricGrid(content, plainMetrics, inner, unicode);

	if (gpu.metrics.empty() && gpu.processes.empty() && gpu.tables.empty() &&
	    gpu.notes.empty())
		appendWrapped(content, i18n::tr(i18n::Text::NoteNoTelemetry), theme::Role::Muted,
		              inner, unicode, "\xC2\xB7 ");
	for (const auto &note : gpu.notes) appendWrapped(content, note, theme::Role::Muted, inner, unicode,
	                                                 "\xC2\xB7 ");
	// Em terminais baixos, prioriza processos (navegáveis) sobre tabelas extras.
	const bool compact = interactive_ && height_ < 32;
	if (!compact)
		for (const auto &table : gpu.tables) appendTable(content, table, inner, unicode);
	const bool selectedGpu = index == view.selectedGpu;
	appendProcesses(content, gpu, inner, processLimit, unicode, selectedGpu,
	                view.selectedProcess);

	while (!content.empty() && content.back().empty()) content.pop_back();

	std::string left = selectedGpu && interactive_
	                       ? (unicode ? " \xE2\x96\xB8 GPU " : " > GPU ")
	                       : "   GPU ";
	left += std::to_string(index);
	if (!gpu.name.empty()) left += " \xC2\xB7 " + gpu.name;
	left += " ";
	std::string right;
	const auto history = history_.find(historyKey(gpu));
	if (history != history_.end() && !history->second.empty() &&
	    history->second.back() >= 0) {
		const std::vector<double> values(history->second.begin(), history->second.end());
		const int sparkWidth = std::max(
			1, std::min(std::clamp(inner / 4, 6, 16), static_cast<int>(values.size())));
		right = text::sparkline(values, sparkWidth, unicode) + " " +
		        fmt::percent(values.back()) + " ";
	}
	return panel(theme_, left, right, content, width);
}

std::vector<std::string> Renderer::helpPanel(int width) const {
	const bool unicode = theme_.unicode();
	std::vector<SegLine> content;
	const std::pair<const char *, i18n::Text> keys[] = {
		{"q, Ctrl+C", i18n::Text::HelpQuit},
		{"\xE2\x86\x91 / \xE2\x86\x93", i18n::Text::HelpMoveProcess},
		{"Tab", i18n::Text::HelpSwitchGpu},
		{"Enter / Esc", i18n::Text::HelpSelectProcess},
		{"r", i18n::Text::HelpRefresh},
		{"+ / -", i18n::Text::HelpFasterSlower},
		{"p, space", i18n::Text::HelpPause},
		{"h, ?", i18n::Text::HelpToggle},
		{"--once", i18n::Text::HelpOnce},
		{"--no-clear", i18n::Text::HelpNoClear},
		{"--ascii", i18n::Text::HelpAscii},
	};
	for (const auto &[key, description] : keys) {
		content.push_back({{text::padRight(key, 14), theme::Role::Accent},
		                   {i18n::tr(description), theme::Role::Value}});
	}
	(void)unicode;
	return panel(theme_, i18n::tr(i18n::Text::Help), "", content, width);
}

std::string Renderer::render(const Sample &sample, const ViewState &view) const {
	const bool unicode = theme_.unicode();
	// Em terminais muito largos, mantém uma coluna de leitura confortável.
	const int width = std::max(20, std::min(width_, 160));
	const int margin = std::max(0, (width_ - width) / 2);

	// A ajuda vira uma coluna lateral quando há largura sobrando; caso
	// contrário continua acima do conteúdo.
	const bool sideHelp = view.showHelp && width >= 110;
	const int helpWidth = sideHelp ? std::clamp(width / 3, 40, 52) : width;
	const int leftWidth = sideHelp ? width - helpWidth - 2 : width;

	// Em modo interativo toda linha ocupa a largura inteira para que um quadro
	// novo sobrescreva completamente o anterior (sem sobras ao redimensionar).
	const auto blank = [&](int columns) {
		return interactive_ ? std::string(static_cast<size_t>(columns), ' ')
		                    : std::string();
	};
	const auto notice = [&](const std::string &message, theme::Role role,
	                        int columns) {
		auto value = text::truncate(message, columns, unicode);
		if (interactive_) value = text::padRight(value, columns);
		return theme_.paint(role, value);
	};

	Lines left;
	if (view.showHelp && !sideHelp) {
		auto help = helpPanel(width);
		left.insert(left.end(), help.begin(), help.end());
		left.push_back(blank(width));
	}

	const GpuInfo *focusedGpu =
		sample.gpus.empty()
			? nullptr
			: &sample.gpus[std::min(view.selectedGpu, sample.gpus.size() - 1)];
	const ProcessRow *focusedProcess = nullptr;
	if (view.processSelected && focusedGpu && !focusedGpu->processes.empty())
		focusedProcess =
			&focusedGpu->processes[std::min(view.selectedProcess,
			                               focusedGpu->processes.size() - 1)];

	const int gpuCount = std::max<int>(1, static_cast<int>(sample.gpus.size()));
	const int processLimit =
		interactive_
			? std::clamp((height_ - (focusedProcess ? 16 : 10)) / gpuCount / 2, 1, 12)
			: 50;

	for (size_t offset = 0; offset < sample.gpus.size(); ++offset) {
		// Selected adapter first: Tab always reaches a visible panel even on short terminals.
		const size_t i = interactive_ ?
			(std::min(view.selectedGpu, sample.gpus.size() - 1) + offset) % sample.gpus.size() :
			offset;
		auto lines = gpuPanel(sample.gpus[i], i, view, processLimit, leftWidth);
		left.insert(left.end(), lines.begin(), lines.end());
		left.push_back(blank(leftWidth));
	}

	if (sample.gpus.empty()) {
		std::vector<SegLine> content;
		if (sample.messages.empty()) {
			content.push_back(
				{{i18n::tr(i18n::Text::NoAdapters), theme::Role::Value}});
		} else {
			for (const auto &message : sample.messages)
				appendWrapped(content, message, theme::Role::Warn, leftWidth - 2,
				              unicode);
		}
		content.push_back({});
		appendWrapped(content, i18n::tr(i18n::Text::NoGpuHint), theme::Role::Muted,
		              leftWidth - 2, unicode);
		auto lines = panel(theme_, i18n::tr(i18n::Text::NoGpuTitle), sample.platform,
		                   content, leftWidth);
		left.insert(left.end(), lines.begin(), lines.end());
		left.push_back(blank(leftWidth));
	} else {
		for (const auto &message : sample.messages)
			left.push_back(notice(" ! " + message, theme::Role::Warn, leftWidth));
	}

	if (!sample.system.empty()) {
		std::vector<SegLine> content;
		std::vector<const Metric *> metrics;
		for (const auto &metric : sample.system) metrics.push_back(&metric);
		appendMetricGrid(content, metrics, leftWidth - 2, unicode);
		auto lines =
			panel(theme_, i18n::tr(i18n::Text::System), "", content, leftWidth);
		left.insert(left.end(), lines.begin(), lines.end());
		left.push_back(blank(leftWidth));
	}

	while (!left.empty() && left.back().find_first_not_of(' ') == std::string::npos)
		left.pop_back();

	Lines right;
	if (sideHelp) right = helpPanel(helpWidth);

	Lines body;
	body.push_back(headerLine(theme_, sample, view, width));
	body.push_back(overviewLine(theme_, sample, view, width));
	if (!view.notice.empty())
		body.push_back(notice(" ! " + view.notice, theme::Role::Warn, width));
	if (interactive_ && focusedProcess && height_ >= 24) {
		std::vector<SegLine> detail;
		SegLine nameLine;
		nameLine.push_back(
			{std::string(i18n::tr(i18n::Text::DetailPid)) + " ", theme::Role::Label});
		nameLine.push_back({focusedProcess->pid, theme::Role::Value});
		nameLine.push_back({"  ", theme::Role::Muted});
		nameLine.push_back(
			{focusedProcess->name.empty() ? "?" : focusedProcess->name,
			 theme::Role::Title});
		detail.push_back(nameLine);
		detail.push_back(metricGaugeLine(
			{i18n::tr(i18n::Text::LabelGpu), focusedProcess->gpu, focusedProcess->usage},
			width - 2, unicode));
		const auto addField = [&](SegLine &line, i18n::Text label,
		                          const std::string &value, theme::Role role) {
			if (!line.empty()) line.push_back({"  \xC2\xB7  ", theme::Role::Muted});
			line.push_back({std::string(i18n::tr(label)) + " ", theme::Role::Label});
			line.push_back({value.empty() ? "N/A" : value, role});
		};
		SegLine usageLine;
		addField(usageLine, i18n::Text::DetailApi, focusedProcess->api,
		         focusedProcess->api == "N/A" ? theme::Role::Muted : theme::Role::Value);
		addField(usageLine, i18n::Text::DetailEngines, focusedProcess->engines,
		         theme::Role::Muted);
		detail.push_back(usageLine);
		SegLine memoryLine;
		addField(memoryLine, i18n::Text::DetailMemory, focusedProcess->memory,
		         theme::Role::Value);
		addField(memoryLine, i18n::Text::DetailAdapter, focusedGpu->name,
		         theme::Role::Muted);
		detail.push_back(memoryLine);
		auto detailLines = panel(
			theme_,
			std::string(i18n::tr(i18n::Text::SelectedProcess)) + " \xC2\xB7 GPU " +
				std::to_string(view.selectedGpu),
			"", detail, width);
		body.insert(body.end(), detailLines.begin(), detailLines.end());
		body.push_back(blank(width));
	}
	if (sideHelp) {
		const auto merged = mergeColumns(left, right, leftWidth, 2, helpWidth);
		body.insert(body.end(), merged.begin(), merged.end());
	} else {
		body.insert(body.end(), left.begin(), left.end());
	}

	Lines footer;
	footer.push_back(theme_.paint(theme::Role::Border,
	                              text::repeat(unicode ? "\xE2\x94\x81" : "-", width)));
	footer.push_back(footerLine(theme_, view, width, interactive_));

	if (interactive_) {
		const int maxBody = std::max(1, height_ - static_cast<int>(footer.size()));
		if (static_cast<int>(body.size()) > maxBody) {
			const std::string clipped =
				notice(i18n::tr(i18n::Text::Truncated), theme::Role::Muted, width);
			if (maxBody > 1) {
				body.resize(static_cast<size_t>(maxBody - 1));
				body.push_back(clipped);
			} else {
				body.resize(1);
				body[0] = clipped;
			}
		}
		while (static_cast<int>(body.size() + footer.size()) < height_)
			body.push_back(blank(width));
	}
	body.insert(body.end(), footer.begin(), footer.end());

	const std::string indent(static_cast<size_t>(margin), ' ');
	std::string output;
	for (size_t i = 0; i < body.size(); ++i) {
		if (i != 0) output += '\n';
		if (!body[i].empty()) output += indent + body[i];
		if (interactive_ && width_ > width)
			output += std::string(static_cast<size_t>(width_ - width - margin), ' ');
	}
	return output;
}

} // namespace gtop::tui
