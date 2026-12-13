#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <dnx/ui/component.h>

namespace dnx::ui {
namespace {
bool same(Rect a, Rect b) {
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

bool same(Viewport a, Viewport b) {
  return a.logical.width == b.logical.width &&
         a.logical.height == b.logical.height && same(a.bounds, b.bounds);
}

bool contains(Rect r, Point p) {
  return p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h;
}

Rect intersect(Rect a, Rect b) {
  const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
  return {x, y, std::max(0.f, std::min(a.x + a.w, b.x + b.w) - x),
          std::max(0.f, std::min(a.y + a.h, b.y + b.h) - y)};
}
} // namespace

Rect Layout::snap(Rect rect) const {
  const auto pixels = viewport.pixelBounds(rect);
  auto a = viewport.toLogical({pixels.x, pixels.y});
  auto b = viewport.toLogical({pixels.x + pixels.w, pixels.y + pixels.h});
  // Keep full-screen overlays in logical space, including fractional origins.
  if (rect.x == 0) {
    a.x = 0;
  }
  if (rect.y == 0) {
    a.y = 0;
  }
  if (rect.x + rect.w == viewport.logical.width) {
    b.x = float(viewport.logical.width);
  }
  if (rect.y + rect.h == viewport.logical.height) {
    b.y = float(viewport.logical.height);
  }
  return {a.x, a.y, b.x - a.x, b.y - a.y};
}

Component::~Component() {
  if (parent_) {
    parent_->invalidate();
    auto &siblings = parent_->children_;
    const auto it = std::find_if(siblings.begin(), siblings.end(),
                                 [this](Child c) { return c.node == this; });
    const auto index = static_cast<std::size_t>(it - siblings.begin());
    if (index < parent_->first_) {
      --parent_->first_;
    }
    if (parent_->end_ != std::dynamic_extent && index < parent_->end_) {
      --parent_->end_;
    }
    siblings.erase(it);
  } else if (context_) {
    if (context_->root_ == this) {
      context_->root_ = nullptr;
    }
    invalidatePaint();
  }
  bind(nullptr);
  for (auto child : children_) {
    child.node->parent_ = nullptr;
  }
}

void Component::attach(Component &child, float weight) {
  if (child.parent_ || child.context_) {
    throw std::logic_error("Component already attached");
  }
  for (auto *ancestor = this; ancestor; ancestor = ancestor->parent_) {
    if (ancestor == &child) {
      throw std::logic_error("Cyclic component tree");
    }
  }
  if (!std::isfinite(weight) || weight < 0) {
    throw std::invalid_argument("Invalid layout weight");
  }
  children_.push_back({&child, weight});
  child.parent_ = this;
  child.bind(context_);
  invalidate();
}

void Component::bind(Context *context) {
  if (context_ == context) {
    return;
  }
  if (context_) {
    animate(false);
    context_->forget(*this);
  }
  context_ = context;
  id_ = context ? context->nextId_++ : 0;
  dirty_ = Dirty::Measure;
  bounds_ = clip_ = {};
  for (auto child : children_) {
    child.node->bind(context);
  }
}

bool Component::pressed() const {
  return context_ && context_->captured() == this;
}

bool Component::hovered() const { return context_ && context_->hover_ == this; }

void Component::setEnabled(bool enabled) {
  if (enabled_ == enabled) {
    return;
  }
  enabled_ = enabled;
  if (context_ && !enabled) {
    if (pressed()) {
      context_->cancel();
    }
    if (hovered()) {
      context_->setHover(nullptr);
    }
  }
  invalidatePaint();
}

void Component::recycle() {
  if (context_) {
    if (hovered()) {
      context_->setHover(nullptr);
    }
    if (pressed()) {
      context_->cancel();
    }
  }
  hide();
  for (auto child : children_) {
    child.node->recycle();
  }
}

void Component::animate(bool active) {
  if (!context_ || animating_ == active) {
    return;
  }
  animating_ = active;
  if (active) {
    context_->animations_.push_back(this);
  } else {
    std::erase(context_->animations_, this);
  }
}

void Component::invalidatePaint() {
  if (context_) {
    context_->redraw_ = true;
  }
}

void Component::markDirty(Dirty level) {
  invalidatePaint();
  for (auto *node = this; node && node->dirty_ < level; node = node->parent_) {
    node->dirty_ = level;
  }
}

void Component::invalidate() { markDirty(Dirty::Measure); }
void Component::invalidatePlacement() { markDirty(Dirty::Placement); }

void Component::resetLayout(Dirty level) {
  dirty_ = std::max(dirty_, level);
  for (auto child : children_) {
    child.node->resetLayout(level);
  }
}

SizeHint Component::measure(const Layout &layout, Extent available) {
  if (context_ && !needsMeasure() && available == constraint_) {
    return hint_;
  }
  hint_ = onMeasure(layout, available);
  constraint_ = available;
  dirty_ = Dirty::Placement;
  return hint_;
}

void Component::arrange(const Layout &layout, Rect area) {
  const auto previous = clip_;
  bounds_ = layout.snap(area);
  clip_ = parent_
              ? intersect(bounds_, parent_->clip_)
              : intersect(bounds_, {0, 0, float(layout.viewport.logical.width),
                                    float(layout.viewport.logical.height)});
  if (context_ && dirty_ == Dirty::Clean && same(area_, area) &&
      same(previous, clip_)) {
    return;
  }
  area_ = area;
  onArrange(layout, area);
  dirty_ = Dirty::Clean;
}

std::span<const Component::Child> Component::visibleChildren() const {
  return children().subspan(first_, std::min(end_, children_.size()) - first_);
}

void Component::hide() {
  if (clip_.w <= 0 || clip_.h <= 0) {
    return;
  }
  clip_ = {};
  interactionChanged();
  for (auto child : visibleChildren()) {
    child.node->hide();
  }
}

void Component::setVisibleRange(std::size_t first, std::size_t end) {
  const auto previousEnd = std::min(end_, children_.size());
  for (auto i = first_; i < std::min(first, previousEnd); ++i) {
    children_[i].node->hide();
  }
  for (auto i = std::max(first_, end); i < previousEnd; ++i) {
    children_[i].node->hide();
  }
  first_ = first;
  end_ = end;
}

Component *Component::pick(Point point) {
  if (!enabled_ || !contains(clip_, point)) {
    return nullptr;
  }
  const auto visible = visibleChildren();
  for (auto it = visible.rbegin(); it != visible.rend(); ++it) {
    if (auto *child = it->node->pick(point)) {
      return child;
    }
  }
  return acceptsPoint(point) ? this : nullptr;
}

void Component::paint(render::Canvas &canvas, const Style &style) const {
  if (clip_.w <= 0 || clip_.h <= 0) {
    return;
  }
  // Each child's clip already includes all ancestors.
  if (hasContent()) {
    auto region = clip_;
    if (parent_ && !clipToOwnHeight()) {
      region.y = parent_->clip_.y;
      region.h = parent_->clip_.h;
    }
    auto clip = canvas.clip(region);
    onDraw(canvas, style);
  }
  for (auto child : visibleChildren()) {
    child.node->paint(canvas, style);
  }
}

Context::~Context() { unmount(); }

void Context::mount(Component &root) {
  if (root_ == &root) {
    return;
  }
  if (root.parent_ || root.context_) {
    throw std::logic_error("Expected an unattached root");
  }
  unmount();
  root_ = &root;
  root_->bind(this);
  redraw_ = true;
}

void Context::unmount() {
  cancel();
  closePopup();
  setHover(nullptr);
  if (root_) {
    root_->bind(nullptr);
    root_ = nullptr;
    redraw_ = true;
  }
}

void Context::setStyle(Style style) {
  style_ = std::move(style);
  if (popup_) {
    popup_->resetLayout(Component::Dirty::Measure);
  }
  if (root_) {
    root_->resetLayout(Component::Dirty::Measure);
    redraw_ = true;
  }
}

void Context::setMinimumTouch(float minimum) {
  if (style_.minTouch == minimum) {
    return;
  }
  auto updated = style_;
  updated.minTouch = minimum;
  setStyle(std::move(updated));
}

void Context::layout(Viewport viewport, const MeasureText &measure) {
  if (!root_ || (!needsLayout() && same(viewport_, viewport))) {
    return;
  }

  if (!viewport.valid()) {
    throw std::invalid_argument("Empty UI viewport");
  }

  const Layout pass{style_, measure, viewport};
  const Extent size{float(viewport.logical.width),
                    float(viewport.logical.height)};

  if (!same(viewport_, viewport)) {
    // Text and size hints use logical units. A change to output pixels
    // alone affects snapped bounds and clips, not the measured content.
    if (viewport_.valid()) {
      const bool resized = viewport.logical.width != viewport_.logical.width ||
                           viewport.logical.height != viewport_.logical.height;
      if (popup_) {
        popup_->resetLayout(Component::Dirty::Measure);
      }
      root_->resetLayout(resized ? Component::Dirty::Measure
                                 : Component::Dirty::Placement);
    }
    redraw_ = true;
  }

  if (root_->needsMeasure()) {
    root_->measure(pass, size);
  }

  root_->arrange(pass, {0, 0, size.width, size.height});
  viewport_ = viewport;

  if (popup_) {
    layoutPopup(pass);
  }

  if (auto *selected = std::exchange(pendingReveal_, nullptr)) {
    for (auto *node = selected; node->parent_; node = node->parent_) {
      node->parent_->reveal(*node);
    }
    layoutPopup(pass);
  }
}

void Context::layout(render::Canvas &canvas) {
  layout(canvas.viewport(), [&](const render::TextRun &run, float) {
    return canvas.measure(run);
  });
}

void Context::draw(render::Canvas &canvas) {
  drawPage(canvas);
  if (popup_) {
    drawPopup(canvas);
  }
}

render::TextureView Context::image(const std::string &id, int maxSide) {
  if (auto texture = images_.request(id, maxSide)) {
    return texture->view();
  }
  waitingForImage_ = true;
  return {};
}

void Context::drawPage(render::Canvas &canvas) {
  waitingForImage_ = false;
  if (root_) {
    if (needsLayout() || !same(viewport_, canvas.viewport())) {
      throw std::logic_error("Layout required before drawing");
    }
    root_->paint(canvas, style_);
  }
  redraw_ = false;
}

void Context::drawPopup(render::Canvas &canvas) const {
  canvas.fillRect(popup_->bounds(), style_.panel);
  popup_->paint(canvas, style_);
}

void Context::layoutPopup(const Layout &pass) {
  const auto anchor = anchor_->visibleBounds();
  if (anchor.w <= 0 || anchor.h <= 0) {
    closePopup();
    return;
  }
  const float gap = style_.gap / 3;
  const float above = std::max(0.f, anchor.y - gap);
  const float below =
      std::max(0.f, pass.viewport.logical.height - anchor.y - anchor.h - gap);
  const float width = std::min(float(pass.viewport.logical.width),
                               std::max(popupWidth_, anchor.w));
  const float x = std::clamp(anchor.x + anchor.w - width, 0.f,
                             pass.viewport.logical.width - width);
  const auto hint =
      popup_->measure(pass, {width, std::min(600.f, std::max(above, below))});
  const float height = std::min(hint.preferred.height, std::max(above, below));
  const float y = height <= below ? anchor.y + anchor.h + gap : above - height;
  popup_->arrange(pass, {x, y, width, height});
}

void Context::openPopup(Component &anchor, Component &content,
                        Component *selected, float width) {
  if (selected) {
    auto *node = selected;
    while (node && node != &content) {
      node = node->parent_;
    }
    if (!node) {
      throw std::logic_error("Popup selection belongs to another tree");
    }
  }
  if (anchor.context_ != this || content.parent_ || content.context_ ||
      popup_) {
    throw std::logic_error("Invalid popup");
  }
  cancel();
  setHover(nullptr);
  popupWidth_ = width;
  anchor_ = &anchor;
  popup_ = &content;
  popup_->bind(this);
  pendingReveal_ = selected;
  redraw_ = true;
}

bool Context::closePopup() {
  if (!popup_) {
    return false;
  }
  cancel();
  setHover(nullptr);
  auto *popup = std::exchange(popup_, nullptr);
  popup->bind(nullptr);
  anchor_ = pendingReveal_ = nullptr;
  redraw_ = true;
  return true;
}
} // namespace dnx::ui
