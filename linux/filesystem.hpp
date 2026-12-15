#pragma once

#if defined(GTOP_FORCE_EXPERIMENTAL_FS) || \
	(defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 8)
#include <experimental/filesystem>
namespace gtopfs = std::experimental::filesystem;
#else
#include <filesystem>
namespace gtopfs = std::filesystem;
#endif
