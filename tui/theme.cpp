#include "tui/theme.hpp"

namespace gtop::theme {
namespace {

const char *code(Role role) {
	switch (role) {
	case Role::Title: return "1;97";
	case Role::Accent: return "1;36";
	case Role::Section: return "1;35";
	case Role::Label: return "2;37";
	case Role::Value: return "37";
	case Role::Good: return "1;32";
	case Role::Warn: return "1;33";
	case Role::Bad: return "1;31";
	case Role::Muted: return "2;37";
	case Role::Border: return "36";
	case Role::Chip: return "1;30;46";
	case Role::Selected: return "7";
	}
	return "0";
}

} // namespace

Role level(double percent) {
	if (percent < 0) return Role::Muted;
	if (percent < 60) return Role::Good;
	if (percent < 85) return Role::Warn;
	return Role::Bad;
}

std::string Theme::paint(Role role, std::string_view value) const {
	if (!color_) return std::string(value);
	return std::string("\033[") + code(role) + "m" + std::string(value) + "\033[0m";
}

} // namespace gtop::theme
