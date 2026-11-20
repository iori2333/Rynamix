#pragma once

#if __has_include(<print>)
#include <print>

namespace dnx {
using std::println;
}
#else
#include <cstdio>
#include <format>
#include <utility>

namespace dnx {
template <typename... Args>
void println(std::FILE *stream, std::format_string<Args...> format,
             Args &&...args) {
  auto line = std::format(format, std::forward<Args>(args)...);
  line.push_back('\n');
  std::fwrite(line.data(), 1, line.size(), stream);
}

} // namespace dnx
#endif
