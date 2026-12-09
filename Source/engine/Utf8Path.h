#pragma once
#include <filesystem>
#include <string>

namespace engine {

// Paths cross this API as UTF-8 std::string. On Windows a plain
// std::filesystem::path(std::string) reads them in the ANSI code page, which
// breaks every non-ASCII file name (accents, em dashes, ...), so convert
// explicitly.
inline std::filesystem::path utf8Path(const std::string& s) {
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
    return std::filesystem::u8path(s);
#endif
}

} // namespace engine
