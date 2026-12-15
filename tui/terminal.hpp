#pragma once

#include <memory>

namespace gtop::term {

struct Size {
	int columns = 80;
	int rows = 24;
};

bool stdoutTty();
bool stdinTty();

// Liga o processamento de sequências ANSI no console do Windows; no-op no resto.
void enableAnsiOutput();

// Garante saída UTF-8 no console do Windows durante a vida do objeto.
class CodePageGuard {
public:
	CodePageGuard();
	~CodePageGuard();
	CodePageGuard(const CodePageGuard &) = delete;
	CodePageGuard &operator=(const CodePageGuard &) = delete;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

Size size();

bool unicodeSupported();

enum class Key {
	None,
	Quit,
	Refresh,
	Faster,
	Slower,
	Pause,
	Help,
	Up,
	Down,
	Left,
	Right,
	Tab,
	BackTab,
	PageUp,
	PageDown,
	Home,
	End,
	Enter,
	Escape,
	Resize,
	Unknown,
};

// Sessão de terminal interativo: modo alternativo, cursor oculto e entrada
// sem eco/linha. Restaura tudo no destrutor, inclusive em Ctrl+C tratado.
class Session {
public:
	explicit Session(bool alternateScreen);
	~Session();
	Session(const Session &) = delete;
	Session &operator=(const Session &) = delete;

	bool interactive() const { return interactive_; }
	Size currentSize() const { return size(); }

	// Espera até timeoutMs (negativo = infinito) por uma tecla.
	Key poll(int timeoutMs);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
	bool interactive_ = false;
};

} // namespace gtop::term
