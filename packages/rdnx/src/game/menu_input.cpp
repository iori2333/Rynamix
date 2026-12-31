#include <dnx/app.h>
#include <dnx/selection_screen.h>
#include <dnx/stage_calibration.h>
#include <dnx/stage_packages.h>
#include <dnx/stage_settings.h>
#include <dnx/window.h>

namespace dnx {
void App::syncSearchInput() {
  if (!selection_) {
    return;
  }
  auto *window = state_.render.window();
  auto &field = selection_->page.search();
  if (!field.focused()) {
    if (SDL_TextInputActive(window)) {
      SDL_StopTextInput(window);
    }
    return;
  }
  const auto viewport = state_.render.viewport();
  if (const auto size = platform::windowMetrics(window)) {
    const auto pixels = viewport.pixelBounds(field.bounds());
    const float sx = float(size->width) / size->pixelWidth;
    const float sy = float(size->height) / size->pixelHeight;
    const SDL_Rect box{int(pixels.x * sx), int(pixels.y * sy),
                       int(pixels.w * sx), int(pixels.h * sy)};
    SDL_SetTextInputArea(window, &box, 0);
  }
  if (!SDL_TextInputActive(window)) {
    SDL_StartTextInput(window);
  }
}

void App::cancelMenuInput() {
  menuPointer_.reset();
  if (stage_ == Stage::Settings) {
    settings_->cancel(*this, state_);
  } else if (stage_ == Stage::Calibration) {
    calibration_->cancel(*this, state_);
  } else if (stage_ == Stage::Packages) {
    packages_->cancel(*this, state_);
  } else {
    if (selection_) {
      selection_->stopMotion();
      selection_->page.search().blur();
      syncSearchInput();
    }
    auto &context = screens_.context();
    context.cancel();
    context.closePopup();
    context.hover({-1, -1});
  }
}

void App::processMenuInput(const SDL_Event &event,
                           const PointerFrame::Event *input) {
  auto &r = state_.render;
  auto &context = screens_.context();

  if (!r.viewport().valid()) {
    return;
  }

  if (input) {
    using Phase = PointerFrame::Phase;
    const ui::Point point{input->x, input->y};
    const double time = input->timestamp * 1.e-9;

    if (input->phase == Phase::Down && !menuPointer_) {
      context.layout(r.canvas());

      if (selection_) {
        auto &field = selection_->page.search();
        const auto box = field.bounds();
        if (point.x < box.x || point.x >= box.x + box.w || point.y < box.y ||
            point.y >= box.y + box.h) {
          field.blur();
        }
      }

      menuPointer_ = input->id;

      if (input->id.source == PointerFrame::Source::Touch) {
        context.hover({-1, -1});
      }

      context.press(point, time);
    } else if (menuPointer_ == input->id) {
      if (input->phase == Phase::Move) {
        // Captured moves use deltas. Arrange once when drawing, even if
        // several touch samples arrive in the same frame.
        context.move(point, time);
        return;
      } else if (input->phase == Phase::Up) {
        context.layout(r.canvas());
        menuPointer_.reset();
        context.release(point, time);
      } else if (input->phase == Phase::Cancel) {
        cancelMenuInput();
      }
    }

    syncSearchInput();
    return;
  }

  const auto window = SDL_GetWindowID(r.window());
  const bool modalOpen = activeDialog() && activeDialog()->open();

  if (!modalOpen && selection_ && selection_->page.search().focused()) {
    auto &field = selection_->page.search();

    if (event.type == SDL_EVENT_TEXT_INPUT && event.text.windowID == window) {
      field.insert(event.text.text);
    }

    if (event.type == SDL_EVENT_TEXT_EDITING && event.edit.windowID == window) {
      field.compose(event.edit.text ? event.edit.text : "");
    }

    if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == window) {
      switch (event.key.key) {
      case SDLK_BACKSPACE:
        field.eraseBackward();
        break;
      case SDLK_ESCAPE:
        field.clear();
        break;
      case SDLK_RETURN:
      case SDLK_KP_ENTER:
        field.blur();
        syncSearchInput();
        break;
      case SDLK_V:
        if (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
          if (auto *text = SDL_GetClipboardText()) {
            field.insert(text);
            SDL_free(text);
          }
        }
        break;
      }
    }
  }

  const auto logical = [&](float x, float y) {
    const auto size = platform::windowMetrics(r.window());
    if (!size) {
      return ui::Point{-1, -1};
    }
    const auto pixel = size->toPixels(x, y);
    return r.viewport().toLogical({pixel.x, pixel.y});
  };

  if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.windowID == window &&
      event.motion.which != SDL_TOUCH_MOUSEID && !menuPointer_) {
    context.layout(r.canvas());
    context.hover(logical(event.motion.x, event.motion.y));
  }

  if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
    context.hover({-1, -1});
  }

  if (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.windowID == window &&
      !menuPointer_) {
    context.layout(r.canvas());
    const auto &wheel = event.wheel;
    context.scroll(
        logical(wheel.mouse_x, wheel.mouse_y),
        wheel.y * (wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? 96.f : -96.f));
  }
}
} // namespace dnx
