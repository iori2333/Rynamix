#pragma once
#include <filesystem>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include "dnx/note_geometry.h"

namespace dnx {
struct SpriteStyle {
    std::string name;
    Point size, pivot;
    std::array<float, 4> color;
};
struct LayoutNode {
    float worldX, worldY, scaleX, scaleY, rot;
    std::optional<SpriteStyle> sprite;
};
class Layout {
public:
    void load(const std::filesystem::path& file);
    const LayoutNode& node(std::string_view path) const;
    const NoteMovement& movement(std::string_view prefab) const;
    float pianoWidth() const { return pianoWidth_; }
private:
    std::unordered_map<std::string, LayoutNode> nodes_;
    std::unordered_map<std::string, NoteMovement> movements_;
    float pianoWidth_ = 0;
};
}
