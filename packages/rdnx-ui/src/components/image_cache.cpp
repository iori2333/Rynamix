#include <algorithm>
#include <array>
#include <cstdio>
#include <map>

#include <dnx/render/device.h>
#include <dnx/task.h>
#include <dnx/ui/image_cache.h>

namespace dnx::ui {
namespace {
struct Key {
  std::string id;
  int maxSide;
  bool operator==(const Key &) const = default;
};

struct KeyView {
  std::string_view id;
  int maxSide;
};

struct KeyLess {
  using is_transparent = void;

  bool operator()(const Key &a, const Key &b) const noexcept {
    return a.id == b.id ? a.maxSide < b.maxSide : a.id < b.id;
  }
  bool operator()(const Key &a, const KeyView &b) const noexcept {
    return a.id == b.id ? a.maxSide < b.maxSide : a.id < b.id;
  }
  bool operator()(const KeyView &a, const Key &b) const noexcept {
    return a.id == b.id ? a.maxSide < b.maxSide : a.id < b.id;
  }
};

struct Entry {
  render::Texture texture;
  std::uint64_t lastUse;
};

struct Pending {
  Key key;
  Task<render::Image> decode;
};

render::Image decodeImage(const ImageCache::Loader &loader, const Key &key) {
  auto surface = loader(key.id);
  const int longest = std::max(surface.width(), surface.height());
  if (key.maxSide <= 0 || longest <= key.maxSide) {
    return surface;
  }
  const float scale = static_cast<float>(key.maxSide) / longest;
  return surface.scaled(
      {std::max(1, static_cast<int>(surface.width() * scale)),
       std::max(1, static_cast<int>(surface.height() * scale))});
}
} // namespace

struct ImageCache::State {
  Loader loader;
  std::map<Key, Entry, KeyLess> textures_;
  std::array<Pending, 2> pending;
  std::uint64_t clock_ = 0, pixels_ = 0;

  void store(Key key, render::Texture texture) {
    // Keep recent backgrounds without retaining the entire library on the GPU.
    constexpr std::uint64_t maxPixels = 24 * 1024 * 1024;
    const auto area = [](const render::Texture &t) {
      return std::uint64_t(t.w) * t.h;
    };
    pixels_ += area(texture);
    while (!textures_.empty() &&
           (pixels_ > maxPixels || textures_.size() >= 96)) {
      const auto oldest = std::ranges::min_element(
          textures_, {}, [](const auto &pair) { return pair.second.lastUse; });
      pixels_ -= area(oldest->second.texture);
      textures_.erase(oldest);
    }
    textures_.emplace(std::move(key), Entry{std::move(texture), ++clock_});
  }
};

ImageCache::ImageCache() : state_(std::make_unique<State>()) {}
ImageCache::~ImageCache() = default;

void ImageCache::setLoader(Loader loader) {
  clear();
  state_->loader = std::move(loader);
}

void ImageCache::clear() {
  auto fresh = std::make_unique<State>();
  fresh->loader = std::move(state_->loader);
  state_ = std::move(fresh);
}

std::optional<render::Texture> ImageCache::request(std::string_view id,
                                                   int maxSide) {
  auto &state = *state_;

  if (id.empty() || !state.loader) {
    return render::Texture{};
  }

  const KeyView view{id, maxSide};

  if (auto it = state.textures_.find(view); it != state.textures_.end()) {
    it->second.lastUse = ++state.clock_;
    return it->second.texture;
  }

  // Limit in-flight work without queuing stale rows during a fling.
  Pending *free = nullptr;

  for (auto &job : state.pending) {
    if (!job.decode.valid()) {
      free = &job;
    } else if (job.key.maxSide == maxSide && job.key.id == id) {
      return std::nullopt;
    }
  }

  if (free) {
    Key key{std::string(id), maxSide};
    free->key = key;
    free->decode.start([loader = state.loader, key = std::move(key)] {
      return decodeImage(loader, key);
    });
  }

  return std::nullopt;
}

render::TextureView ImageCache::preview(std::string_view id, int maxSide) {
  auto &state = *state_;
  if (auto it = state.textures_.find(KeyView{id, maxSide});
      it != state.textures_.end()) {
    it->second.lastUse = ++state.clock_;
    return it->second.texture.view();
  }
  if (auto it = state.textures_.find(KeyView{id, 0});
      it != state.textures_.end()) {
    it->second.lastUse = ++state.clock_;
    return it->second.texture.view();
  }
  for (const auto &job : state.pending) {
    if (job.decode.valid() && job.key.maxSide == 0 && job.key.id == id) {
      return {};
    }
  }
  if (auto texture = request(id, maxSide)) {
    return texture->view();
  }
  return {};
}

bool ImageCache::upload(render::Device &device) {
  for (auto &job : state_->pending) {
    if (!job.decode.ready()) {
      continue;
    }
    render::Texture texture;
    try {
      texture = device.upload(job.decode.get());
    } catch (const std::exception &error) {
      std::fprintf(stderr, "load image %s: %s\n", job.key.id.c_str(),
                   error.what());
    }
    state_->store(std::move(job.key), std::move(texture));
    return true;
  }
  return false;
}
} // namespace dnx::ui
