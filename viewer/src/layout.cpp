#include "dnx/layout.h"

#include "dnx/pathutil.h"

#include <print>
#include <string>

#include "dnx/json.h"

namespace dnx {

namespace fs = std::filesystem;

bool Layout::load(const fs::path& jsonPath) {
    std::string err;
    auto doc = json::Value::parseFile(jsonPath, &err);
    if (!doc || !doc->isObj()) {
        std::println(stderr, "layout: cannot read {}: {}", pathToUtf8(jsonPath), err);
        return false;
    }

    const json::Value* scene = doc->get("scene");
    if (!scene || !scene->isObj()) {
        std::println(stderr, "layout: {} has no 'scene' object", pathToUtf8(jsonPath));
        return false;
    }

    // 1080 world units tall == 2 * orthoSize.
    if (const json::Value* cams = scene->get("cameras");
        cams && cams->isArr() && !cams->arr.empty()) {
        for (const auto& c : cams->arr) {
            const json::Value* size = c ? c->get("orthoSize") : nullptr;
            if (size && size->asNum() > 0) {
                orthoSize_ = (float)size->asNum();
                break;
            }
        }
    }

    const json::Value* nodes = scene->get("nodes");
    if (!nodes || !nodes->isArr()) {
        std::println(stderr, "layout: {} has no 'scene.nodes' array", pathToUtf8(jsonPath));
        return false;
    }

    nodes_.reserve(nodes->arr.size());
    for (const auto& n : nodes->arr) {
        if (!n || !n->isObj()) continue;
        LayoutNode node;
        if (const json::Value* v = n->get("path")) node.path = v->asStr();

        if (const json::Value* w = n->get("world"); w && w->isArr() && w->arr.size() >= 2) {
            node.worldX = (float)w->arr[0]->asNum();
            node.worldY = (float)w->arr[1]->asNum();
        }
        if (const json::Value* s = n->get("scale"); s && s->isArr() && s->arr.size() >= 2) {
            node.scaleX = (float)s->arr[0]->asNum();
            node.scaleY = (float)s->arr[1]->asNum();
        }
        if (const json::Value* r = n->get("rot")) node.rot = (float)r->asNum();
        nodes_.push_back(std::move(node));
    }

    loaded_ = true;
    std::println(stderr, "layout: {} nodes, orthoSize {}", nodes_.size(), orthoSize_);
    return true;
}

const LayoutNode* Layout::find(std::string_view path) const {
    for (const auto& n : nodes_) {
        if (n.path == path) return &n;
    }
    return nullptr;
}

std::pair<float, float> Layout::world(std::string_view path, float fallbackX,
                                      float fallbackY) const {
    if (const LayoutNode* n = find(path)) return {n->worldX, n->worldY};
    return {fallbackX, fallbackY};
}

}  // namespace dnx
