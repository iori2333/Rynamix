#include "dnx/platform.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace dnx {
void prepareConsole() {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
#endif
}
} // namespace dnx
