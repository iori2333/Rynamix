#include <algorithm>
#include <cmath>

#include <dnx/game/playfield_renderer.h>
#include <dnx/render/device.h>
#include "strip.h"

namespace dnx::game {
JudgmentLine JudgmentLine::compose(render::Device &device,
                                   const std::array<render::Image, 6> &images,
                                   float length, float center) {
  const int width = std::max(1, static_cast<int>(std::round(length)));
  const auto &[start, body, end, glowStart, glowBody, glowEnd] = images;
  const int height =
      glowBody ? std::max(body.height(), glowBody.height()) : body.height();
  const auto layer = [&](const render::Image &first,
                         const render::Image &middle,
                         const render::Image &last) {
    auto surface = render::Image::blank({width, height});
    const int y = (height - middle.height()) / 2;
    const int left = std::min(first.width(), width / 2);
    const int right = std::min(last.width(), width / 2);
    surface.blit(first, 0, y, left);
    surface.blit(middle, left, y, width - left - right);
    surface.blit(last, width - right, y, right);
    return surface;
  };
  auto core = layer(start, body, end);
  auto image =
      glowBody ? device.uploadOverlay(layer(glowStart, glowBody, glowEnd), core)
               : device.upload(core);
  return {std::move(image), std::max(0.f, center - body.height() * .5f)};
}

namespace {
void drawLine(render::Canvas &renderer, const render::TextureView &image,
              NoteSide side, float length, float brightness = 1,
              float alpha = 1) {
  const bool center = side == NoteSide::Center;
  const float half = length / 2;
  const float radius = image.h * .5f;
  const Point origin =
      center ? Point{canvas::centerX, field::pianoY}
             : Point{side == NoteSide::Left ? canvas::mirrorX(field::sideX)
                                            : field::sideX,
                     half};
  drawStripPart(renderer, image, side, origin, {-half, -radius}, {half, radius},
                {brightness, brightness, brightness, alpha});
}

double transitionAnticipateBars(const Chart &chart, float scrollSpeed) {
  const double travel = scrollTiming(scrollSpeed, chart.barPerMin).travelBars();
  const double barSec = chart.barDurationSeconds();
  if (barSec > 0.0) {
    return std::min(travel, 0.5 / barSec);
  }
  return travel;
}

double transitionExitBars(const Chart &chart) {
  const double barSec = chart.barDurationSeconds();
  return barSec > 0.0 ? 0.25 / barSec : 0.15;
}

double transitionSettleBars(const Chart &chart) {
  const double barSec = chart.barDurationSeconds();
  return barSec > 0.0 ? 0.05 / barSec : 0.03;
}

bool approachingSideSwitchPulse(const Chart &chart, NoteSide side, double now,
                                float scrollSpeed) {
  const auto next = chart.nextSideSwitch(side, now);
  if (!next || next->fromRegion == next->toRegion) {
    return false;
  }
  const double anticipate = transitionAnticipateBars(chart, scrollSpeed);
  const double remaining = static_cast<double>(next->nextNoteTime) - now;
  if (remaining <= 0.0 || remaining > anticipate) {
    return false;
  }
  const double barSec = chart.barDurationSeconds();
  const double remSec = barSec > 0.0 ? remaining * barSec : remaining;
  return static_cast<int>(remSec / (7.0 / 60.0)) % 2 == 1;
}
} // namespace

void FieldRenderer::SideCue::reset(std::span<const Note> notes, double now,
                                   double lead) {
  cursor_ = 0;
  lastSpawn_ = -10;
  elapsed_ = duration;
  while (cursor_ < notes.size() && notes[cursor_].time - now <= lead) {
    if (notes[cursor_].type != NoteType::Bar && notes[cursor_].time > now) {
      lastSpawn_ = now;
    }
    ++cursor_;
  }
}
void FieldRenderer::SideCue::update(std::span<const Note> notes, double now,
                                    double dt, double lead) {
  elapsed_ = std::min(duration, elapsed_ + dt);
  while (cursor_ < notes.size()) {
    const auto &note = notes[cursor_];
    if (note.type == NoteType::Bar) {
      ++cursor_;
      continue;
    }
    // CMP_RegionPad.updateNoteTime @ 0x14627F4; Mixer @ 0x14606B4.
    if (note.type != NoteType::Sub && note.time - now < lead + 1 &&
        now - lastSpawn_ > lead + 1) {
      lastSpawn_ = now;
      elapsed_ = 0;
    }
    if (note.time - now > lead) {
      break;
    }
    if (note.time > now) {
      lastSpawn_ = now;
    }
    ++cursor_;
  }
}
bool FieldRenderer::SideCue::dark() const {
  // Three flashes, each phase lasting seven frames at the reference 60 Hz.
  return elapsed_ < duration && static_cast<int>(elapsed_ / interval) % 2 == 1;
}

void FieldRenderer::update(const Chart &chart, double now, double dt,
                           float scrollSpeed) {
  const double lead = scrollTiming(scrollSpeed, chart.barPerMin).travelBars();
  if (chart.laneEverActive(NoteSide::Left)) {
    cues_[0].update(chart.notesLeft, now, dt, lead);
  }
  if (chart.laneEverActive(NoteSide::Right)) {
    cues_[1].update(chart.notesRight, now, dt, lead);
  }
}

void FieldRenderer::seek(const Chart &chart, double now, float scrollSpeed) {
  const double lead = scrollTiming(scrollSpeed, chart.barPerMin).travelBars();
  const double start = std::min(now, static_cast<double>(chart.timeOffset));
  cues_[0].reset(chart.notesLeft, start, lead);
  cues_[1].reset(chart.notesRight, start, lead);
  const double seconds = audioSeconds(now, chart);
  constexpr double tick = 1.0 / 60;
  for (double elapsed = 0; elapsed < seconds; elapsed += tick) {
    update(chart, chartBars(elapsed, chart), std::min(tick, seconds - elapsed),
           scrollSpeed);
  }
}

void FieldRenderer::draw(render::Canvas &renderer, const FieldVisuals &visuals,
                         const Chart &chart, double now, Judgment judgment,
                         bool apFcIndicator, float scrollSpeed) const {
  auto glow = visuals.apGlow;

  if (apFcIndicator) {
    if (judgment == Judgment::Good) {
      glow = visuals.fcGlow;
    } else if (judgment == Judgment::Miss) {
      glow = visuals.missGlow;
    }
  }

  const double phase = now - std::floor(now);
  const float pulse = static_cast<float>(.5 + std::abs(phase - .5));
  const auto color = [glow, pulse](float alpha) {
    return render::Color{glow.r, glow.g, glow.b, glow.a * alpha * pulse};
  };
  // The glow meets the bottom shade one pixel above the judgment line.
  constexpr float shadeTop = field::pianoY - 1;
  constexpr float glowHeight = 248;
  constexpr float glowTop = shadeTop - glowHeight;
  constexpr float split = glowHeight * .55f;
  const auto middle = color(.15f);
  renderer.gradient({0, glowTop, canvas::width, split}, color(0), middle);
  renderer.gradient({0, glowTop + split, canvas::width, glowHeight - split},
                    middle, color(.3f));
  constexpr render::Color shade{0, 0, 0, 184.f / 255};
  renderer.fillRect({0, shadeTop, canvas::width, canvas::height - shadeTop},
                    shade);
  const float sideLength = visuals.edges.pianoTop;

  for (bool left : {true, false}) {
    const NoteSide side = left ? NoteSide::Left : NoteSide::Right;
    if (chart.initialRegion(side) == RegionType::None) {
      continue;
    }
    const bool dark = cues_[left ? 0 : 1].dark() ||
                      approachingSideSwitchPulse(chart, side, now, scrollSpeed);
    if (dark) {
      constexpr float width = canvas::width - field::sideX;
      renderer.fillRect({left ? 0.f : field::sideX, 0, width, sideLength},
                        shade);
    }
    drawLine(renderer, visuals.sideLine, side, sideLength, dark ? 0.f : 1.f);
  }

  drawLine(renderer, visuals.pianoLine, NoteSide::Center, canvas::width);
}

void FieldRenderer::drawSliders(render::Canvas &renderer,
                                const FieldVisuals &visuals, const Chart &chart,
                                SliderLayer layer,
                                std::array<float, 2> positions, double now,
                                float scrollSpeed) const {
  const double travel = scrollTiming(scrollSpeed, chart.barPerMin).travelBars();
  const double anticipate = transitionAnticipateBars(chart, scrollSpeed);
  const double exitDur = transitionExitBars(chart);
  const double settle = transitionSettleBars(chart);

  for (const bool left : {true, false}) {
    const NoteSide side = left ? NoteSide::Left : NoteSide::Right;
    const RegionType initial = chart.initialRegion(side);
    if (initial == RegionType::None) {
      continue;
    }

    const auto switches = chart.sideSwitches(side);
    float alpha = 0.f;
    float outwardOffset = 0.f;

    if (switches.empty()) {
      alpha = initial == RegionType::Mixer ? 1.f : 0.f;
    } else {
      // Walk derived note-driven switches to find the exact
      // visibility/animation state at `now`:
      // - Mixer -> Pad finishes sliding out BEFORE the arriving Pad note
      //   reaches the judgment line (starting right after the last Mixer Chain
      //   once the incoming Pad note enters the playfield).
      // - Pad -> Mixer slides in semi-transparently AFTER the preceding Pad
      //   note settles, locking solid before the first Mixer Chain hits.
      RegionType state = initial;
      bool handled = false;
      for (const auto &sw : switches) {
        const double tNext = static_cast<double>(sw.nextNoteTime);
        if (sw.fromRegion == RegionType::Mixer &&
            sw.toRegion == RegionType::Pad) {
          const double minStart =
              sw.hasPrevNote ? static_cast<double>(sw.prevNoteTime) + settle
                             : tNext - exitDur;
          const double desiredStart = std::min(tNext - exitDur, tNext - travel);
          const double exitStart =
              std::min(tNext, std::max(minStart, desiredStart));
          const double exitEnd = std::min(tNext, exitStart + exitDur);
          if (now < exitStart) {
            alpha = 1.f;
            handled = true;
            break;
          }
          if (now < exitEnd && exitEnd > exitStart) {
            const float p = std::clamp(
                static_cast<float>((now - exitStart) / (exitEnd - exitStart)),
                0.f, 1.f);
            alpha = 1.f - p;
            outwardOffset = p * 70.f;
            handled = true;
            break;
          }
          state = RegionType::Pad;
        } else if (sw.fromRegion == RegionType::Pad &&
                   sw.toRegion == RegionType::Mixer) {
          const double minStart =
              sw.hasPrevNote ? static_cast<double>(sw.prevNoteTime) + settle
                             : tNext - anticipate;
          const double antStart =
              std::min(tNext, std::max(minStart, tNext - anticipate));
          const double antEnd =
              std::min(tNext, std::max(antStart, tNext - settle));
          if (now < antStart) {
            alpha = 0.f;
            handled = true;
            break;
          }
          if (now < antEnd && antEnd > antStart) {
            const float p = std::clamp(
                static_cast<float>((now - antStart) / (antEnd - antStart)), 0.f,
                1.f);
            const float eased = 1.f - (1.f - p) * (1.f - p);
            alpha = 0.15f + 0.50f * eased;
            outwardOffset = (1.f - eased) * 70.f;
            handled = true;
            break;
          }
          state = RegionType::Mixer;
        } else {
          if (now < sw.switchBar) {
            alpha = state == RegionType::Mixer ? 1.f : 0.f;
            handled = true;
            break;
          }
          state = sw.toRegion;
        }
      }
      if (!handled) {
        alpha = state == RegionType::Mixer ? 1.f : 0.f;
      }
    }

    if (alpha <= 0.001f) {
      continue;
    }

    const float x = field::sideX + outwardOffset;
    const Point origin{left ? canvas::mirrorX(x) : x, positions[left ? 0 : 1]};
    constexpr Point sliderSize{87, 242};
    const Point size{left ? -sliderSize.x : sliderSize.x, sliderSize.y};
    const auto &image =
        layer == SliderLayer::Body ? visuals.sliderBody : visuals.sliderFrame;
    renderer.sprite(image, {.origin = {origin.x, origin.y},
                            .size = {size.x, size.y},
                            .tint = {1.f, 1.f, 1.f, alpha}});
  }
}

} // namespace dnx::game
