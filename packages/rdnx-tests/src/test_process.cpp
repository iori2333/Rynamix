#include "dnx/platform.h"

namespace {
struct TestProcess {
  TestProcess() { dnx::platform::initialize(); }
};

const TestProcess testProcess;
} // namespace
