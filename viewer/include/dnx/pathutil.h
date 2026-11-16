// UTF-8 rendering of filesystem paths.
//
// std::filesystem::path::string() converts through the ANSI code page on
// Windows and throws for names outside it (the library has songs like
// "Anökumene"); u8string() returns char8_t, which std::format cannot print.
// Going through the native character type avoids both.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace dnx {

std::filesystem::path pathFromUtf8(std::string_view text);

std::string pathToUtf8(const std::filesystem::path& p);

}  // namespace dnx
