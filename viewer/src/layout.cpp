#include "dnx/layout.h"
#include "dnx/json.h"

namespace dnx {
void Layout::load(const std::filesystem::path& file) {
    const auto data = readJson(file);
    nodes_.clear();
    movements_.clear();
    auto readNodes = [&](const auto& items) {
        for (const auto& item : items) {
            const auto& world = item.at("world");
            const auto& scale = item.at("scale");
            LayoutNode node{world.at(0), world.at(1), scale.at(0), scale.at(1), item.at("rot"), {}};
            if (item.contains("renderer")) {
                const auto& sprite = item.at("renderer");
                node.sprite = SpriteStyle{sprite.at("sprite"),
                    {sprite.at("size").at(0), sprite.at("size").at(1)},
                    {sprite.at("pivot").at(0), sprite.at("pivot").at(1)},
                    sprite.at("color").template get<std::array<float, 4>>()};
            }
            nodes_.emplace(item.at("path").template get<std::string>(), std::move(node));
        }
    };
    readNodes(data.at("scene").at("nodes"));
    readNodes(data.at("prefabs").at("sharedassets3.assets").at("nodes"));
    for (const auto& item : data.at("monobehaviours").at("level3")) {
        if (item.at("class") == "CMP_RegionPiano") pianoWidth_ = item.at("fields").at("_WIDTH");
    }
    for (const auto& item : data.at("monobehaviours").at("sharedassets3.assets")) {
        if (item.at("class") != "CNoteMovement") continue;
        const auto& fields = item.at("fields");
        auto point = [&](const char* key) {
            const auto& p = fields.at(key);
            return Point{p.at("x"), p.at("y")};
        };
        movements_.emplace(item.at("path").get<std::string>(),
                           NoteMovement{point("m_startLoc"), point("m_endLoc"), point("m_exitLoc"),
                                        fields.at("m_enterSpeed"), fields.at("m_exitSpeed")});
    }
}
const LayoutNode& Layout::node(std::string_view path) const { return nodes_.at(std::string(path)); }
const NoteMovement& Layout::movement(std::string_view path) const { return movements_.at(std::string(path)); }
}
