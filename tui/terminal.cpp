#include "tui/terminal.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <io.h>
#else
#include <csignal>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace gtop::term {
namespace {

Size fromEnvironment() {
	Size result;
	if (const char *columns = std::getenv("COLUMNS")) {
		const int value = std::atoi(columns);
		if (value > 0) result.columns = value;
	}
	if (const char *rows = std::getenv("LINES")) {
		const int value = std::atoi(rows);
		if (value > 0) result.rows = value;
	}
	return result;
}

Size clampSize(Size size) {
	size.columns = std::max(20, size.columns);
	size.rows = std::max(5, size.rows);
	return size;
}

} // namespace

#ifdef _WIN32
struct Session::Impl {
	HANDLE input = INVALID_HANDLE_VALUE;
	DWORD savedInputMode = 0;
	bool haveInputMode = false;
	bool alternate = false;
};

struct CodePageGuard::Impl {
	UINT saved = 0;
	bool active = false;
	DWORD savedOutputMode = 0;
	bool haveOutputMode = false;
};

CodePageGuard::CodePageGuard() : impl_(std::make_unique<Impl>()) {
	if (!stdoutTty()) return;
	impl_->haveOutputMode = GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),
		&impl_->savedOutputMode) != 0;
	impl_->saved = GetConsoleOutputCP();
	if (impl_->saved == 0) return;
	if (SetConsoleOutputCP(CP_UTF8)) impl_->active = impl_->saved != CP_UTF8;
}

CodePageGuard::~CodePageGuard() {
	if (impl_->active) SetConsoleOutputCP(impl_->saved);
	if (impl_->haveOutputMode)
		SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), impl_->savedOutputMode);
}

bool stdoutTty() { return _isatty(_fileno(stdout)) != 0; }
bool stdinTty() { return _isatty(_fileno(stdin)) != 0; }

void enableAnsiOutput() {
	if (!stdoutTty()) return;
	HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD mode = 0;
	if (GetConsoleMode(output, &mode))
		SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING |
		                           ENABLE_PROCESSED_OUTPUT);
}

Size size() {
	CONSOLE_SCREEN_BUFFER_INFO info{};
	if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info))
		return clampSize({info.srWindow.Right - info.srWindow.Left + 1,
		                  info.srWindow.Bottom - info.srWindow.Top + 1});
	return clampSize(fromEnvironment());
}

bool unicodeSupported() {
	const char *ascii = std::getenv("GTOP_ASCII");
	return !(ascii && std::string(ascii) == "1");
}

Session::Session(bool alternateScreen) : impl_(std::make_unique<Impl>()) {
	interactive_ = stdinTty() && stdoutTty();
	if (!interactive_) return;

	enableAnsiOutput();
	impl_->input = GetStdHandle(STD_INPUT_HANDLE);

	DWORD mode = 0;
	if (GetConsoleMode(impl_->input, &mode)) {
		impl_->savedInputMode = mode;
		impl_->haveInputMode = true;
		DWORD raw = mode;
		raw &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT |
		         ENABLE_MOUSE_INPUT | ENABLE_QUICK_EDIT_MODE);
		raw |= ENABLE_EXTENDED_FLAGS | ENABLE_WINDOW_INPUT;
		SetConsoleMode(impl_->input, raw);
	}

	if (alternateScreen) {
		std::cout << "\033[?1049h\033[H\033[2J\033[?25l" << std::flush;
		impl_->alternate = true;
	}
}

Session::~Session() {
	if (impl_->alternate) std::cout << "\033[?25h\033[?1049l" << std::flush;
	if (impl_->haveInputMode) SetConsoleMode(impl_->input, impl_->savedInputMode);
}

Key Session::poll(int timeoutMs) {
	if (!interactive_) {
		Sleep(static_cast<DWORD>(std::max(0, timeoutMs)));
		return Key::None;
	}
	const auto deadline = timeoutMs < 0
	                          ? std::chrono::steady_clock::time_point::max()
	                          : std::chrono::steady_clock::now() +
	                                std::chrono::milliseconds(timeoutMs);
	for (;;) {
		DWORD wait = INFINITE;
		if (timeoutMs >= 0) {
			const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
			                           deadline - std::chrono::steady_clock::now())
			                           .count();
			if (remaining <= 0) return Key::None;
			wait = static_cast<DWORD>(remaining);
		}
		if (WaitForSingleObject(impl_->input, wait) != WAIT_OBJECT_0) return Key::None;
		INPUT_RECORD record{};
		DWORD read = 0;
		if (!ReadConsoleInputW(impl_->input, &record, 1, &read) || read == 0)
			return Key::None;
		if (record.EventType == WINDOW_BUFFER_SIZE_EVENT) return Key::Resize;
		if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;

		const KEY_EVENT_RECORD &key = record.Event.KeyEvent;
		const bool control =
			(key.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
		if (control && (key.wVirtualKeyCode == 'C' || key.uChar.UnicodeChar == 3))
			return Key::Quit;
		switch (key.wVirtualKeyCode) {
		case VK_UP: return Key::Up;
		case VK_DOWN: return Key::Down;
		case VK_LEFT: return Key::Left;
		case VK_RIGHT: return Key::Right;
		case VK_TAB:
			return (key.dwControlKeyState & SHIFT_PRESSED) != 0 ? Key::BackTab
			                                                    : Key::Tab;
		case VK_PRIOR: return Key::PageUp;
		case VK_NEXT: return Key::PageDown;
		case VK_HOME: return Key::Home;
		case VK_END: return Key::End;
		case VK_RETURN: return Key::Enter;
		case VK_ESCAPE: return Key::Escape;
		default: break;
		}
		switch (key.uChar.UnicodeChar) {
		case 'q': case 'Q': return Key::Quit;
		case 'r': case 'R': return Key::Refresh;
		case '+': case '=': return Key::Faster;
		case '-': case '_': return Key::Slower;
		case 'p': case 'P': case ' ': return Key::Pause;
		case 'h': case 'H': case '?': return Key::Help;
		case 3: return Key::Quit;
		default: break;
		}
	}
}

#else

namespace {
volatile std::sig_atomic_t g_resized = 0;
volatile std::sig_atomic_t g_quit = 0;

void onWindowChange(int) { g_resized = 1; }
void onQuit(int) { g_quit = 1; }
} // namespace

struct CodePageGuard::Impl {};

CodePageGuard::CodePageGuard() : impl_(std::make_unique<Impl>()) {}
CodePageGuard::~CodePageGuard() = default;

struct Session::Impl {
	termios saved{};
	bool haveSaved = false;
	struct sigaction savedAction {};
	bool haveAction = false;
	struct sigaction savedTerm {};
	struct sigaction savedInt {};
	bool haveTerm = false;
	bool haveInt = false;
	bool alternate = false;
	std::string pending;
};

bool stdoutTty() { return isatty(STDOUT_FILENO) != 0; }
bool stdinTty() { return isatty(STDIN_FILENO) != 0; }

void enableAnsiOutput() {}

Size size() {
	winsize window{};
	if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) == 0 && window.ws_col > 0)
		return clampSize({window.ws_col, window.ws_row});
	return clampSize(fromEnvironment());
}

bool unicodeSupported() {
	const char *ascii = std::getenv("GTOP_ASCII");
	if (ascii && std::string(ascii) == "1") return false;
	for (const char *name : {"LC_ALL", "LC_CTYPE", "LANG"}) {
		const char *value = std::getenv(name);
		if (!value || !*value) continue;
		std::string locale(value);
		std::transform(locale.begin(), locale.end(), locale.begin(),
		               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return locale.find("utf-8") != std::string::npos ||
		       locale.find("utf8") != std::string::npos;
	}
	return true;
}

namespace {

Key parseKey(std::string &buffer) {
	if (buffer.empty()) return Key::None;
	const auto byte = static_cast<unsigned char>(buffer[0]);
	if (byte == 3) {
		buffer.erase(0, 1);
		return Key::Quit;
	}
	if (byte == 27) {
		if (buffer.size() == 1) return Key::None;
		if (buffer[1] == '[' || buffer[1] == 'O') {
			size_t index = 2;
			while (index < buffer.size() && !(buffer[index] >= 0x40 && buffer[index] <= 0x7E))
				++index;
			if (index >= buffer.size()) return Key::None;
			const char final = buffer[index];
			const std::string parameters = buffer.substr(2, index - 2);
			buffer.erase(0, index + 1);
			switch (final) {
			case 'A': return Key::Up;
			case 'B': return Key::Down;
			case 'C': return Key::Right;
			case 'D': return Key::Left;
			case 'Z': return Key::BackTab;
			case 'H': return Key::Home;
			case 'F': return Key::End;
			case '~':
				if (parameters == "5") return Key::PageUp;
				if (parameters == "6") return Key::PageDown;
				if (parameters == "1" || parameters == "7") return Key::Home;
				if (parameters == "4" || parameters == "8") return Key::End;
				return Key::Unknown;
			default: return Key::Unknown;
			}
		}
		buffer.erase(0, 2);
		return Key::Unknown;
	}
	buffer.erase(0, 1);
	switch (byte) {
	case 'q': case 'Q': return Key::Quit;
	case 'r': case 'R': return Key::Refresh;
	case '+': case '=': return Key::Faster;
	case '-': case '_': return Key::Slower;
	case 'p': case 'P': case ' ': return Key::Pause;
	case 'h': case 'H': case '?': return Key::Help;
	case '\t': return Key::Tab;
	case '\r': case '\n': return Key::Enter;
	default: return Key::Unknown;
	}
}

} // namespace

Session::Session(bool alternateScreen) : impl_(std::make_unique<Impl>()) {
	interactive_ = stdinTty() && stdoutTty();
	if (!interactive_) return;

	if (tcgetattr(STDIN_FILENO, &impl_->saved) == 0) {
		impl_->haveSaved = true;
		termios raw = impl_->saved;
		raw.c_lflag &= ~(ICANON | ECHO | ISIG);
		raw.c_iflag &= ~(IXON | ICRNL);
		raw.c_cc[VMIN] = 0;
		raw.c_cc[VTIME] = 0;
		tcsetattr(STDIN_FILENO, TCSANOW, &raw);
	}

	struct sigaction action {};
	action.sa_handler = onWindowChange;
	sigemptyset(&action.sa_mask);
	if (sigaction(SIGWINCH, &action, &impl_->savedAction) == 0)
		impl_->haveAction = true;
	g_quit = 0;
	g_resized = 0;
	action.sa_handler = onQuit;
	impl_->haveTerm = sigaction(SIGTERM, &action, &impl_->savedTerm) == 0;
	impl_->haveInt = sigaction(SIGINT, &action, &impl_->savedInt) == 0;

	if (alternateScreen) {
		std::cout << "\033[?1049h\033[H\033[2J\033[?25l" << std::flush;
		impl_->alternate = true;
	}
}

Session::~Session() {
	if (impl_->alternate) std::cout << "\033[?25h\033[?1049l" << std::flush;
	if (impl_->haveAction) sigaction(SIGWINCH, &impl_->savedAction, nullptr);
	if (impl_->haveSaved) tcsetattr(STDIN_FILENO, TCSANOW, &impl_->saved);
	if (impl_->haveTerm) sigaction(SIGTERM, &impl_->savedTerm, nullptr);
	if (impl_->haveInt) sigaction(SIGINT, &impl_->savedInt, nullptr);
}

Key Session::poll(int timeoutMs) {
	if (!interactive_) {
		fd_set none;
		FD_ZERO(&none);
		timeval wait{};
		wait.tv_sec = std::max(0, timeoutMs) / 1000;
		wait.tv_usec = (std::max(0, timeoutMs) % 1000) * 1000;
		select(0, &none, nullptr, nullptr, &wait);
		return Key::None;
	}
	if (g_quit) return Key::Quit;
	if (g_resized) {
		g_resized = 0;
		return Key::Resize;
	}
	if (!impl_->pending.empty()) {
		const Key key = parseKey(impl_->pending);
		if (key != Key::None) return key;
	}
	// Um ESC sozinho pode ser a tecla Escape ou o começo de uma sequência de
	// seta que ainda não chegou. Espera alguns milissegundos por mais bytes
	// antes de decidir.
	const bool pendingEscape =
		impl_->pending.size() == 1 && impl_->pending[0] == '\x1b';
	fd_set readSet;
	FD_ZERO(&readSet);
	FD_SET(STDIN_FILENO, &readSet);
	timeval wait{};
	timeval *waitPointer = nullptr;
	int waitMs = timeoutMs;
	if (pendingEscape) waitMs = waitMs < 0 ? 10 : std::min(waitMs, 10);
	if (waitMs >= 0) {
		wait.tv_sec = waitMs / 1000;
		wait.tv_usec = (waitMs % 1000) * 1000;
		waitPointer = &wait;
	}
	const int ready = select(STDIN_FILENO + 1, &readSet, nullptr, nullptr, waitPointer);
	if (g_quit) return Key::Quit;
	if (ready < 0) return g_resized ? (g_resized = 0, Key::Resize) : Key::None;
	if (ready == 0) {
		if (pendingEscape) {
			impl_->pending.clear();
			return Key::Escape;
		}
		return Key::None;
	}
	char buffer[64];
	const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
	if (count <= 0) return Key::None;
	impl_->pending.append(buffer, static_cast<size_t>(count));
	return parseKey(impl_->pending);
}

#endif

} // namespace gtop::term
