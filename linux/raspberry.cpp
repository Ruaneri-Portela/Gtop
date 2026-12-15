#include "vendors.hpp"

#include "core/format.hpp"
#include "core/i18n.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>

namespace {
struct Queue {
	uint64_t timestamp = 0, jobs = 0, runtime = 0;
};
using QueueStats = std::map<std::string, Queue>;

QueueStats readQueues(const gtopfs::path &path) {
	QueueStats result;
	std::ifstream input(path / "gpu_stats");
	std::string line;
	while (std::getline(input, line)) {
		std::istringstream fields(line);
		std::string name;
		Queue queue;
		if (fields >> name >> queue.timestamp >> queue.jobs >> queue.runtime)
			result[name] = queue;
	}
	return result;
}
} // namespace

void videoCoreTables(const GpuDevice &gpu, std::vector<gtop::Table> &tables,
                     std::vector<gtop::Metric> &metrics) {
	static std::map<std::string, QueueStats> previousByGpu;
	auto current = readQueues(gpu.path);
	auto &previous = previousByGpu[gpu.pci];

	gtop::Table table;
	table.title = gtop::i18n::tr(gtop::i18n::Text::LabelVideoCoreQueues);
	table.headers = {gtop::i18n::tr(gtop::i18n::Text::LabelQueue),
	                 gtop::i18n::tr(gtop::i18n::Text::Busy),
	                 gtop::i18n::tr(gtop::i18n::Text::LabelJobs)};
	if (current.empty()) {
		table.note = gtop::i18n::tr(gtop::i18n::Text::LabelGpuStatsUnavailable);
		tables.push_back(std::move(table));
		return;
	}
	double maxBusy = -1;
	for (const auto &[name, queue] : current) {
		std::string busy = "N/A";
		const auto old = previous.find(name);
		if (old != previous.end() && queue.timestamp > old->second.timestamp &&
		    queue.runtime >= old->second.runtime) {
			const double percent =
				std::min(100.0, 100.0 *
				                    static_cast<double>(queue.runtime - old->second.runtime) /
				                    static_cast<double>(queue.timestamp - old->second.timestamp));
			busy = gtop::fmt::percent(percent);
			maxBusy = std::max(maxBusy, percent);
		}
		table.rows.push_back({name, busy, std::to_string(queue.jobs)});
	}
	previous = std::move(current);
	tables.push_back(std::move(table));
	if (maxBusy >= 0)
		metrics.push_back({gtop::i18n::tr(gtop::i18n::Text::LabelGpu),
		                   gtop::fmt::percent(maxBusy), maxBusy});
}
