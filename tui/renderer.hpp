#pragma once

#include "core/model.hpp"
#include "tui/theme.hpp"

#include <deque>
#include <map>
#include <string>
#include <vector>

namespace gtop::tui {

struct ViewState {
	std::string date;
	std::string clock;
	double uptimeSeconds = 0;
	int intervalMs = 1000;
	bool paused = false;
	bool showHelp = false;
	std::string notice;
	unsigned long long sampleNumber = 0;
	size_t selectedGpu = 0;
	size_t selectedProcess = 0;
	bool processSelected = true;
};

// Desenha uma amostra em texto pronto para o terminal. Mantém o histórico
// usado pelo sparkline entre quadros; não escreve em stdout.
class Renderer {
public:
	Renderer(int width, int height, theme::Theme theme, bool interactive);

	void resize(int width, int height);

	// Chamar uma vez por amostra nova.
	void observe(const Sample &sample);

	std::string render(const Sample &sample, const ViewState &view) const;

private:
	std::vector<std::string> gpuPanel(const GpuInfo &gpu, size_t index,
	                                  const ViewState &view, int processLimit,
	                                  int width) const;
	std::vector<std::string> helpPanel(int width) const;

	int width_ = 80;
	int height_ = 24;
	theme::Theme theme_;
	bool interactive_ = false;
	std::map<std::string, std::deque<double>> history_;
};

} // namespace gtop::tui
