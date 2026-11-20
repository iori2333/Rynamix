#include "dnx/platform.h"
#include "dnx/resources.h"
#include "platform_internal.h"
#include <cstdlib>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif
#include <physfs.h>
#include <windows.h>

namespace dnx::platform {
std::filesystem::path musicPackagesDirectory() {
  return desktopMusicPackagesDirectory();
}
bool initializeVfs() { return PHYSFS_init(nullptr) != 0; }
void mountDefaultResources(Vfs &vfs) { vfs.mount(desktopResourceSource()); }

void initializeNativeProcess() {
  SetConsoleOutputCP(CP_UTF8);
  SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#ifdef _MSC_VER
  _set_error_mode(_OUT_TO_STDERR);
  _set_abort_behavior(0, _CALL_REPORTFAULT);
#ifdef _DEBUG
  _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
  _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
#endif
}
SDL_Window *createWindow(std::string_view title, int width, int height) {
  return createDesktopWindow(title, width, height);
}
LifecycleEvent classifyLifecycleEvent(const SDL_Event &event) {
  switch (event.type) {
  case SDL_EVENT_WINDOW_MINIMIZED:
    return LifecycleEvent::Suspend;
  case SDL_EVENT_WINDOW_RESTORED:
    return LifecycleEvent::Resume;
  default:
    return LifecycleEvent::None;
  }
}
} // namespace dnx::platform
