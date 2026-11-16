// Layout: the play-field anchors, read from viewer/assets/layout.json.
//
// That file is produced by tools/extract/dump_layout.py from the shipped
// scene, so nothing in the viewer invents a coordinate. Nodes are addressed by
// their GameObject path inside the scene, e.g.
//     "MapPlayer/Grade/GradeLeft/ScoreMeter/Wrap/NumberView/0"
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dnx {

struct LayoutNode {
    std::string path;
    float worldX = 0, worldY = 0;   // scene units, y up, origin at centre
    float scaleX = 1, scaleY = 1;
    float rot = 0;
};

class Layout {
public:
    bool load(const std::filesystem::path& jsonPath);

    const LayoutNode* find(std::string_view path) const;

    // Convenience: the node's world position, or a fallback when absent.
    std::pair<float, float> world(std::string_view path, float fallbackX,
                                  float fallbackY) const;

    // Orthographic camera size, which sets world units per pixel.
    float orthoSize() const { return orthoSize_; }

    bool valid() const { return loaded_; }

private:
    std::vector<LayoutNode> nodes_;
    float orthoSize_ = 540.f;
    bool loaded_ = false;
};

}  // namespace dnx
