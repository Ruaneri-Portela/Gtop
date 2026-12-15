#pragma once

#include "core/model.hpp"

#include <memory>

namespace gtop {

// Contrato entre a TUI e a implementação de cada sistema operacional.
// O provedor mantém estado entre amostras para calcular deltas.
class GpuProvider {
public:
	virtual ~GpuProvider() = default;
	virtual Sample sample() = 0;
};

// Implementado pelo arquivo de plataforma selecionado no CMake.
std::unique_ptr<GpuProvider> createPlatformProvider();

} // namespace gtop
