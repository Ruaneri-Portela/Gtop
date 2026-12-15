#pragma once

#include <string>
#include <string_view>

namespace gtop::theme {

enum class Role {
	Title,
	Accent,
	Section,
	Label,
	Value,
	Good,
	Warn,
	Bad,
	Muted,
	Border,
	Chip,
	Selected,
};

// Cor associada a um percentual de utilização.
Role level(double percent);

class Theme {
public:
	Theme(bool color, bool unicode) : color_(color), unicode_(unicode) {}

	bool color() const { return color_; }
	bool unicode() const { return unicode_; }

	std::string paint(Role role, std::string_view value) const;

private:
	bool color_ = false;
	bool unicode_ = true;
};

} // namespace gtop::theme
