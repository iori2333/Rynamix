#include "dnx/pathutil.h"

namespace dnx {

std::string pathToUtf8(const std::filesystem::path& p) {
    // u8string() is exact but yields char8_t; widen to the native encoding
    // first so the result is directly printable and openable.
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

}  // namespace dnx
