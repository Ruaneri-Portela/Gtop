#pragma once

#include <string>
#include <vector>

namespace gtop {

// Uma leitura rotulada exibida no painel de uma GPU.
struct Metric {
	std::string label;
	std::string value = "N/A";
	// 0..100 quando o valor pode ser desenhado como medidor; negativo caso contrário.
	double utilization = -1.0;
	// Medidor secundário é desenhado em tom apagado.
	bool secondary = false;
};

// Uma linha da tabela de processos.
struct ProcessRow {
	std::string pid;
	std::string name;
	std::string api;
	std::string engines;
	std::string memory;
	std::string gpu = "N/A";
	double usage = -1.0;
};

// Tabela genérica para dados específicos de plataforma (filas, clientes...).
struct Table {
	std::string title;
	std::vector<std::string> headers;
	std::vector<std::vector<std::string>> rows;
	std::string note;
};

// Tudo o que a TUI precisa saber sobre um adaptador de GPU.
struct GpuInfo {
	std::string name;
	std::string vendor;
	std::string driver;
	std::string pci;
	std::string technology;
	std::string processSource;
	std::vector<Metric> metrics;
	std::vector<ProcessRow> processes;
	std::vector<Table> tables;
	std::vector<std::string> notes;
	std::string architecture; // GPU generation, independent of API/driver.
	std::string adapterId; // Stable native adapter identity, not merely model/device ID.
};

// Uma amostra completa de todos os dispositivos da máquina.
struct Sample {
	std::string platform;
	std::vector<GpuInfo> gpus;
	std::vector<Metric> system;
	std::vector<std::string> messages;
};

} // namespace gtop
