#pragma once

#include <dnx/resources.h>

namespace test {
inline const dnx::ResourceId catalog("catalog.json");
inline const dnx::ResourceId cue("test/cue.wav");
inline const dnx::ResourceId tutorial("tutorial/tutorial.json");

// Replace the search path before the first read. A missing fixture must
// fail here, never resolve against an installed game or developer checkout.
inline void mountAssets() { dnx::resources().useSource(DNX_TEST_ARCHIVE); }
} // namespace test
