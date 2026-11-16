#include "dnx/gameplay_ending.h"
#include "dnx/json.h"
#include "dnx/resources.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace dnx {
void GameplayEnding::load(Renderer &r) {
  const auto root = gameAssets / "data/endings";
  auto source = readJson(root / "full_combo.json");
  comboDuration_ = source.at("duration");
  comboRate_ = source.at("rate");
  for (const auto &data : source.at("meshes")) {
    Mesh mesh;
    mesh.texture =
        r.loadImage(ResourceId::fromUri(data.at("texture").get<std::string>()));
    SDL_SetTextureBlendMode(mesh.texture.tex, SDL_BLENDMODE_ADD);
    mesh.indices = data.at("indices").get<std::vector<int>>();
    const auto &color = data.at("color");
    for (const auto &uv : data.at("uv")) {
      mesh.vertices.push_back(
          {{0, 0}, {color[0], color[1], color[2], color[3]}, {uv[0], uv[1]}});
    }
    const auto name = data.at("name").get<std::string>();
    mesh.lettering = name == "FC.000" || name == "FC.002";
    if (mesh.lettering) {
      mesh.perfectTexture = r.loadImage(
          ResourceId::fromUri(data.at("apTexture").get<std::string>()));
      SDL_SetTextureBlendMode(mesh.perfectTexture.tex, SDL_BLENDMODE_ADD);
      mesh.perfectIndices = data.at("apIndices").get<std::vector<int>>();
      for (const auto &uv : data.at("apUV")) {
        mesh.perfectVertices.push_back({{0, 0}, {1, 1, 1, 1}, {uv[0], uv[1]}});
      }
    }
    meshes_.push_back(std::move(mesh));
  }
  for (const auto &data : source.at("frames")) {
    ComboFrame frame;
    frame.dark = data.at("dark");
    frame.alpha = data.at("alpha").get<std::vector<float>>();
    for (const auto &points : data.at("apPoints")) {
      std::vector<SDL_FPoint> positions;
      for (const auto &p : points) {
        positions.push_back({p[0], p[1]});
      }
      frame.perfectPoints.push_back(std::move(positions));
    }
    for (const auto &points : data.at("points")) {
      std::vector<SDL_FPoint> positions;
      for (const auto &p : points) {
        positions.push_back({p[0], p[1]});
      }
      frame.points.push_back(std::move(positions));
    }
    comboFrames_.push_back(std::move(frame));
  }
  source = readJson(root / "failed.json");
  failureDuration_ = source.at("duration");
  failureRate_ = source.at("rate");
  failureBannerScale_ = source.at("bannerScale");
  const auto &title = source.at("title");
  failureTitle_ =
      r.loadImage(ResourceId::fromUri(title.at("texture").get<std::string>()));
  failureTitleSize_ = {title.at("width"), title.at("height")};
  for (const auto &data : source.at("sprites")) {
    const auto &size = data.at("size");
    const auto &pivot = data.at("pivot");
    sprites_.push_back({r.loadImage(ResourceId::fromUri(
                            data.at("texture").get<std::string>())),
                        {size[0], size[1]},
                        {pivot[0], pivot[1]},
                        data.at("banner")});
  }
  for (const auto &data : source.at("frames")) {
    std::vector<SpriteFrame> frame;
    for (const auto &s : data) {
      frame.push_back({s[0], s[1], s[2], s[3], s[4]});
    }
    failureFrames_.push_back(std::move(frame));
  }
}
void GameplayEnding::reset() {
  kind_ = EndingKind::None;
  elapsed_ = 0;
}
void GameplayEnding::begin(EndingKind kind) {
  kind_ = kind;
  elapsed_ = 0;
}
bool GameplayEnding::update(double dt, bool musicFinished) {
  const double duration = kind_ == EndingKind::Failed    ? failedDuration
                          : kind_ == EndingKind::Cleared ? 0
                                                         : successDuration;
  elapsed_ += dt;
  return elapsed_ >= duration && (kind_ == EndingKind::Failed || musicFinished);
}
void GameplayEnding::draw(Renderer &r) {
  if ((kind_ == EndingKind::AllPerfect || kind_ == EndingKind::FullCombo) &&
      elapsed_ >= successDuration) {
    return;
  }
  if (kind_ == EndingKind::Failed) {
    const float time =
        static_cast<float>(std::min(elapsed_, failureDuration_)) * failureRate_;
    const auto index = static_cast<std::size_t>(time);
    const auto next = std::min(index + 1, failureFrames_.size() - 1);
    const float blend = time - index;
    for (std::size_t i = 0; i < sprites_.size(); ++i) {
      const auto &sprite = sprites_[i];
      const auto &a = failureFrames_[index][i];
      const auto &b = failureFrames_[next][i];
      const float verticalScale = sprite.banner ? failureBannerScale_ : 1;
      r.drawWorldTexture(
          sprite.texture,
          {std::lerp(a.x, b.x, blend),
           std::lerp(a.y, b.y, blend) * verticalScale},
          {sprite.size.x * std::lerp(a.sx, b.sx, blend),
           sprite.size.y * std::lerp(a.sy, b.sy, blend) * verticalScale},
          sprite.pivot, 0,
          {1, 1, 1, std::clamp(std::lerp(a.alpha, b.alpha, blend), 0.f, 1.f)});
    }
  } else if (kind_ != EndingKind::Cleared) {
    double sourceTime;
    if (elapsed_ < .6) {
      sourceTime = elapsed_ * .35 / .6;
    } else if (elapsed_ < 2.4) {
      sourceTime = .35 + (elapsed_ - .6) * .4 / 1.8;
    } else {
      sourceTime = std::min(
          comboDuration_, .75 + (elapsed_ - 2.4) * (comboDuration_ - .75) / .8);
    }
    const float time = static_cast<float>(sourceTime) * comboRate_;
    const auto index = static_cast<std::size_t>(time);
    const auto next = std::min(index + 1, comboFrames_.size() - 1);
    const float blend = time - index;
    const auto &a = comboFrames_[index];
    const auto &b = comboFrames_[next];
    r.fillRect(
        0, 0, 1280, 720,
        {0, 0, 0,
         static_cast<Uint8>(
             255 * std::clamp(std::lerp(a.dark, b.dark, blend), 0.f, 1.f))});
    for (std::size_t i = 0; i < meshes_.size(); ++i) {
      auto &mesh = meshes_[i];
      const bool perfect = kind_ == EndingKind::AllPerfect && mesh.lettering;
      auto &vertices = perfect ? mesh.perfectVertices : mesh.vertices;
      const auto &indices = perfect ? mesh.perfectIndices : mesh.indices;
      const auto &texture = perfect ? mesh.perfectTexture : mesh.texture;
      const auto &first = perfect ? a.perfectPoints[i] : a.points[i];
      const auto &second = perfect ? b.perfectPoints[i] : b.points[i];
      const float alpha = std::lerp(a.alpha[i], b.alpha[i], blend);
      for (std::size_t j = 0; j < vertices.size(); ++j) {
        vertices[j].position = {std::lerp(first[j].x, second[j].x, blend),
                                std::lerp(first[j].y, second[j].y, blend)};
        vertices[j].color = {1, 1, 1, alpha};
      }
      SDL_RenderGeometry(r.handle(), texture.tex, vertices.data(),
                         static_cast<int>(vertices.size()), indices.data(),
                         static_cast<int>(indices.size()));
    }
  }
  if (kind_ == EndingKind::Failed) {
    const auto alpha =
        static_cast<Uint8>(255 * std::clamp(elapsed_ / .36666667, 0.0, 1.0));
    r.drawTexture(failureTitle_, 640 - failureTitleSize_.x / 2,
                  360 - failureTitleSize_.y / 2, failureTitleSize_.x,
                  failureTitleSize_.y, {255, 118, 138, alpha});
  }
}
} // namespace dnx
