#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace gtop::text {

// Remove controles de terminal e substitui UTF-8 inválido.
std::string sanitize(std::string_view value);

// Largura visível em colunas de terminal (UTF-8, ignorando caracteres de controle).
int displayWidth(std::string_view value);

// Corta preservando os limites de code point e acrescentando reticências.
std::string truncate(std::string_view value, int width, bool unicode);

std::string padRight(std::string_view value, int width);
std::string padLeft(std::string_view value, int width);

std::string repeat(std::string_view unit, int count);

// Medidor 0..100 com preenchimento fracionário quando unicode.
std::string gauge(double percent, int width, bool unicode);

// Histórico compacto de utilização.
std::string sparkline(const std::vector<double> &values, int width, bool unicode);

// Quebra em linhas respeitando espaços e a largura visível.
std::vector<std::string> wrap(std::string_view value, int width);

} // namespace gtop::text
