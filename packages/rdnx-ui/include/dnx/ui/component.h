#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include <dnx/render/canvas.h>
#include <dnx/ui/image_cache.h>
#include <dnx/ui/style.h>

namespace dnx::ui {
using render::Point;
using render::Rect;
using render::Viewport;

struct Extent {
  float width = 0, height = 0;
  bool operator==(const Extent &) const = default;
};

struct SizeHint {
  Extent preferred, minimum;
};

using MeasureText =
    std::function<render::TextMetrics(const render::TextRun &, float)>;

struct Layout {
  const Style &style;
  const MeasureText &measureText;
  Viewport viewport;
  Rect snap(Rect rect) const;
};

enum class Align { Start, Center, End, Stretch };
enum class Axis { Horizontal, Vertical };
enum class Drag { Begin, Move, End, Cancel };
class Context;

// Parents borrow stable instances. Destruction unlinks either end of each edge.
class Component {
public:
  Component() = default;
  virtual ~Component();
  Component(const Component &) = delete;
  Component &operator=(const Component &) = delete;
  std::uint64_t id() const { return id_; }
  Rect bounds() const { return bounds_; }
  Rect visibleBounds() const { return clip_; }
  bool pressed() const;
  bool hovered() const;
  bool enabled() const { return enabled_; }
  void setEnabled(bool enabled);
  bool needsMeasure() const { return dirty_ == Dirty::Measure; }
  SizeHint measure(const Layout &layout, Extent available);
  void arrange(const Layout &layout, Rect area);

protected:
  struct Child {
    Component *node;
    float weight;
  };

  std::span<const Child> children() const { return children_; }
  void attach(Component &child, float weight = 0);
  void setVisibleRange(std::size_t first, std::size_t end);
  void invalidate();
  void invalidatePaint();
  void invalidatePlacement();
  virtual SizeHint onMeasure(const Layout &, Extent) = 0;
  virtual void onArrange(const Layout &, Rect) {}
  // Layout-only containers can skip the backend clip and draw calls.
  virtual bool hasContent() const { return true; }
  virtual bool clipToOwnHeight() const { return true; }
  virtual void onDraw(render::Canvas &, const Style &) const {}
  // Active animations can be drawn by ScreenHost outside the retained layer.
  virtual bool drawsOverlay() const { return false; }
  virtual void drawOverlay(render::Canvas &, const Style &, float) const {}
  virtual void setOverlayPainted(bool) const {}
  // Modal subtrees can be deferred above page overlays and popups.
  virtual bool isTopLayer() const { return false; }
  // ScreenHost draws these only on the mounted root, outside its cached layer.
  virtual void onDrawUnderlay(render::Canvas &, float) const {}
  virtual void onDrawOverlay(render::Canvas &, float) const {}
  // A transparent overlay can let lower siblings receive the pointer.
  virtual bool acceptsPoint(Point) const { return true; }
  virtual bool interactive() const { return false; }
  virtual void activate() {}
  virtual bool longPressable() const { return false; }
  virtual void longPress() {}
  virtual bool scrollBy(float) { return false; }
  virtual bool scrolls(Axis) const { return false; }
  virtual void reveal(const Component &) {}
  virtual bool draggable(Axis) const { return false; }
  virtual void drag(Drag, Point) {}
  virtual void interactionChanged() {}
  virtual void tick(float) {}
  void animate(bool active);
  void recycle();
  Context *context() const { return context_; }
  bool overlayEnabled() const;

private:
  friend class Context;
  friend class ScreenHost;
  enum class Dirty { Clean, Placement, Measure };
  void markDirty(Dirty level);
  void resetLayout(Dirty level);
  void hide();
  std::span<const Child> visibleChildren() const;
  void bind(Context *context);
  Component *pick(Point point);
  void paint(render::Canvas &canvas, const Style &style) const;
  bool enabled_ = true, animating_ = false;
  Context *context_ = nullptr;
  Component *parent_ = nullptr;
  std::vector<Child> children_;
  std::uint64_t id_ = 0;
  std::size_t first_ = 0, end_ = std::dynamic_extent;
  Dirty dirty_ = Dirty::Measure;
  Extent constraint_{};
  SizeHint hint_{};
  Rect area_{}, bounds_{}, clip_{};
};

// One mounted tree. Synchronize data before layout, then draw or dispatch
// logical points against the resulting clipped rectangles.
class Context {
public:
  Context() = default;
  ImageCache &images() { return images_; }
  render::TextureView image(const std::string &id, int maxSide = 0);
  ~Context();
  Context(const Context &) = delete;
  Context &operator=(const Context &) = delete;
  void mount(Component &root);
  void unmount();
  void setStyle(Style style);
  void setMinimumTouch(float minimum);
  const Style &style() const { return style_; }

  bool needsLayout() const {
    return (root_ && root_->dirty_ != Component::Dirty::Clean) ||
           (popup_ && popup_->dirty_ != Component::Dirty::Clean);
  }

  // Only a retained target can reuse a previous draw. Fresh frames always draw.
  bool needsRedraw() const {
    return redraw_ || !paintDirty_.empty() || !popupDirty_.empty();
  }
  void layout(Viewport viewport, const MeasureText &measure);
  void layout(render::Canvas &canvas);
  void draw(render::Canvas &canvas);
  void setInputEnabled(bool enabled);
  bool hitTest(Point point) const;
  bool press(Point point, double time = 0);
  void move(Point point, double time = 0);
  bool release(Point point, double time = 0);
  void hover(Point point);
  void advance(float seconds);
  void openPopup(Component &anchor, Component &content,
                 Component *selected = nullptr, float width = 0);
  bool closePopup();
  bool popupOpen() const { return popup_ != nullptr; }
  void cancel();
  bool scroll(Point point, float delta);
  Component *captured() const { return capture_; }
  Component *root() const { return root_; }

private:
  friend class Component;
  friend class ScreenHost;
  void invalidatePaint(const Component &node);
  void invalidateRegion(const Component &node, render::Rect region);
  void invalidateAll();
  void clearRedraw();
  bool needsFullRedraw() const { return redraw_; }
  const std::vector<render::Rect> &paintRegions() const { return paintDirty_; }
  const std::vector<render::Rect> &popupRegions() const { return popupDirty_; }
  void drawPage(render::Canvas &canvas);
  void drawPageRegion(render::Canvas &canvas, render::Rect region);
  void paintPage(render::Canvas &canvas, const render::Rect *region);
  void drawOverlays(render::Canvas &canvas, float opacity) const;
  void drawPopupOverlays(render::Canvas &canvas, float opacity) const;
  void drawTopLayers(render::Canvas &canvas, float opacity);
  void drawPopup(render::Canvas &canvas);
  Component *pick(Point point) const;
  void forget(Component &);
  void setHover(Component *);
  void layoutPopup(const Layout &);
  float popupWidth_ = 0;
  Component *pendingReveal_ = nullptr;
  Component *popup_ = nullptr, *anchor_ = nullptr, *hover_ = nullptr;
  Component *gesture_ = nullptr, *pan_ = nullptr;
  std::vector<Component *> animations_;
  Point origin_{}, previous_{};
  double lastTime_ = 0;
  float velocity_ = 0;
  Axis axis_ = Axis::Vertical;
  bool dragging_ = false, panning_ = false;
  bool suppressTap_ = false, longPressFired_ = false;
  float hold_ = 0;
  Style style_;
  Viewport viewport_{};
  Component *root_ = nullptr, *capture_ = nullptr;
  std::uint64_t nextId_ = 1;
  ImageCache images_;
  bool waitingForImage_ = false;
  struct OverlayEntry {
    const Component *node;
    render::Rect clip;
  };

  std::vector<render::Rect> paintDirty_, popupDirty_;
  std::vector<OverlayEntry> overlays_, popupOverlays_, topLayers_;
  const render::Rect *paintRegion_ = nullptr;
  bool overlaysEnabled_ = false, allowOverlays_ = false,
       paintIntoPopup_ = false;
  bool redraw_ = false, inputEnabled_ = true;
};

template <class Action> class ActionQueue {
public:
  void push(Action action) { pending_.push_back(std::move(action)); }
  std::vector<Action> take() { return std::exchange(pending_, {}); }

private:
  std::vector<Action> pending_;
};
} // namespace dnx::ui
