#include "core/model.hpp"
#include "tui/renderer.hpp"
#include "tui/text.hpp"
#include "tui/theme.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace {

void require(bool condition, const char *message) {
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
		std::exit(1);
	}
}

gtop::Sample sample() {
	gtop::Sample result;
	result.platform = "Test";
	gtop::GpuInfo gpu;
	gpu.name = "Synthetic GPU";
	gpu.vendor = "Test";
	gpu.driver = "Fixture";
	gpu.pci = "0000:00:00";
	gpu.technology = "Test API";
	gpu.processSource = "fixture";
	gpu.metrics = {{"GPU", "50.0%", 50.0},
	               {"VRAM", "1.0/2.0 GiB", 50.0},
	               {"Shared", "0.5/8.0 GiB", 6.0},
	               {"Temp", "42 C"}};
	gpu.tables = {{{"Engines", {"Engine", "Busy"}, {{"3D", "50.0%"}}, {}}}};
	gpu.processes = {{"123", "demo.exe", "Vulkan", "3D", "10 MiB", "50.0%", 50.0},
	                 {"456", "idle.exe", "OpenCL", "Copy", "2 MiB", "0.0%", 0.0}};
	result.gpus.push_back(std::move(gpu));
	return result;
}

void checkFrame(const std::string &frame, int width, int height, const char *label) {
	std::istringstream input(frame);
	std::string line;
	int lines = 0;
	while (std::getline(input, line)) {
		++lines;
		const int actual = gtop::text::displayWidth(line);
		if (actual != width) {
			std::cerr << "FAIL: " << label << " line " << lines << " has width "
			          << actual << ", expected " << width << "\n";
			std::exit(1);
		}
	}
	if (lines != height) {
		std::cerr << "FAIL: " << label << " rendered " << lines
		          << " lines, expected " << height << "\n";
		std::exit(1);
	}
}

} // namespace

int main() {
	const gtop::Sample data = sample();
	for (const int width : {40, 80, 140, 200}) {
		gtop::tui::Renderer renderer(width, 30, gtop::theme::Theme(false, true), true);
		renderer.observe(data);
		gtop::tui::ViewState view;
		view.clock = "12:00:00";
		view.sampleNumber = 1;
		view.showHelp = true;
		view.selectedGpu = 0;
		view.selectedProcess = 1;
		const std::string frame = renderer.render(data, view);
		const std::string label = "width " + std::to_string(width);
		checkFrame(frame, width, 30, label.c_str());
		require(frame.find("Help") != std::string::npos, "help panel should be present");
		require(frame.find("Synthetic GPU") != std::string::npos,
		        "GPU panel should be present");
		require(frame.find("Selected process") != std::string::npos,
		        "selected process detail should be present");
		require(frame.find("idle.exe") != std::string::npos,
		        "selected process should be shown in the detail card");
		{
			std::istringstream input(frame);
			std::string line;
			bool inDetail = false;
			bool detailGauge = false;
			while (std::getline(input, line)) {
				if (line.find("Selected process") != std::string::npos) inDetail = true;
				if (inDetail && (line.find("\xE2\x96\x88") != std::string::npos ||
				                 line.find("\xE2\x96\x91") != std::string::npos))
					detailGauge = true;
				if (inDetail && line.find("Synthetic GPU") != std::string::npos) break;
			}
			require(detailGauge, "selected process card should include a GPU gauge");
		}
		bool sameLine = false;
		{
			std::istringstream input(frame);
			std::string line;
			while (std::getline(input, line))
				if (line.find("Help") != std::string::npos &&
				    line.find("GPU 0") != std::string::npos)
					sameLine = true;
		}
		if (width >= 110)
			require(sameLine, "help should be a side column on wide terminals");
		else
			require(!sameLine, "help should stack above content on narrow terminals");

		view.processSelected = false;
		const std::string withoutDetail = renderer.render(data, view);
		checkFrame(withoutDetail, width, 30,
		           (label + " without detail").c_str());
		require(withoutDetail.find("Selected process") == std::string::npos,
		        "deselected process should hide the detail card");
		view.processSelected = true;
	}
	{
		auto multi = data;
		auto second = multi.gpus.front();
		second.name = "Second GPU";
		second.pci = "0000:01:00";
		multi.gpus.push_back(second);
		gtop::tui::Renderer renderer(80, 20, gtop::theme::Theme(false, true), true);
		renderer.observe(multi);
		gtop::tui::ViewState view;
		view.selectedGpu = 1;
		view.paused = true;
		const auto frame = renderer.render(multi, view);
		checkFrame(frame, 80, 20, "multi GPU");
		require(frame.find("Second GPU") != std::string::npos, "focused GPU visible");
		require(frame.find("GPU 2/2") != std::string::npos, "adapter overview");
		require(frame.find("PAUSED") != std::string::npos, "pause status visible");
		require(frame.find("GPU 1") < frame.find("GPU 0"), "focused GPU first");
	}
	{
		auto memoryOnly = data;
		memoryOnly.gpus.front().metrics = {{"VRAM", "99%", 99.0}};
		gtop::tui::Renderer renderer(80, 24, gtop::theme::Theme(false, true), false);
		renderer.observe(memoryOnly);
		const auto frame = renderer.render(memoryOnly, {});
		require(frame.find("99.0%") == std::string::npos, "VRAM not GPU history");
		require(frame.find("\xC2\xB7 N/A") == std::string::npos,
		        "unavailable GPU history should not draw a sparkline");
		require(frame.find("VRAM") != std::string::npos,
		        "VRAM metric should still be displayed");
	}
	std::cout << "PASS: responsive renderer layout\n";
	return 0;
}
