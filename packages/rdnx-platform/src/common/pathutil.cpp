#include <dnx/pathutil.h>

namespace dnx {

std::filesystem::path pathFromUtf8(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string pathToUtf8(const std::filesystem::path &p) {
  // SDL accepts UTF-8 on every platform.
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}

} // namespace dnx
