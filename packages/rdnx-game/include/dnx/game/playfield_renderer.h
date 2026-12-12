#pragma once
#include "dnx/game/ending_renderer.h"
#include "dnx/game/field_renderer.h"
#include "dnx/game/hit_effects.h"
#include "dnx/game/note_renderer.h"
#include "dnx/game/session.h"

namespace dnx::game {
struct PlayfieldOptions {
  float scrollSpeed = 1;
  bool accel = false;
  bool apFcIndicator = true;
  bool showMeasureGuides = false;
  bool chainCenterPattern = true;
  ParticleDetail particleDetail = ParticleDetail::More;
};

class PlayfieldRenderer {
public:
  void prepare(const Chart &chart, bool chordCue);
  bool needsChordTextures() const;
  void seek(const Session &session, float scrollSpeed);
  void update(const Session &session, double dt, float scrollSpeed);
  void draw(render::Canvas &canvas, const Session &session,
            const FieldLayout &layout, const PlayfieldVisuals &visuals,
            const FieldAnimations &animations, EndingClips endings,
            PlayfieldOptions options);

private:
  NoteRenderer notes_;
  FieldRenderer field_;
  HitEffects effects_;
  EndingRenderer ending_;
  ChordHighlights highlights_;
};
} // namespace dnx::game
