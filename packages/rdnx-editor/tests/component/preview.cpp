#include <cstring>

#include <SDL3/SDL.h>

#include <dnx/editor/document.h>
#include <dnx/editor/serializer.h>
#include <dnx/platform.h>
#include <dnx/resources.h>
#include <dnx/tests/test.h>
#include <dnx/theme.h>
#include "preview.h"

int testMain() {
  using namespace dnx;
  using namespace dnx::editor;

  platform::initialize();
  expect(SDL_Init(SDL_INIT_VIDEO), "SDL video init for offscreen preview");
  struct Guard {
    ~Guard() { SDL_Quit(); }
  } guard;

  resources().useSource(DNX_TEST_ARCHIVE);
  const auto catalog = loadThemes({});
  expect(!catalog.entries.empty(), "default fixture theme loads");
  const auto &theme = catalog.entries.front();

  ChartDocument doc;
  doc.apply(AddNoteOp{NoteSide::Center, NoteType::Tap, 1.0f, 1.0f, 1.0f});
  doc.apply(AddHoldOp{NoteSide::Center, 1.5f, 2.25f, 2.5f, 1.0f});
  doc.apply(AddNoteOp{NoteSide::Left, NoteType::Chain, 2.0f, 1.0f, 1.0f});
  doc.apply(AddNoteOp{NoteSide::Right, NoteType::Tap, 2.5f, 2.0f, 1.0f});

  const std::uint8_t pngSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};

  // Single playfield frame.
  PlayfieldPreviewOptions single;
  single.bar = 1.0;
  single.width = 480;
  single.height = 270;
  const auto frame = renderPlayfieldPreview(doc.chart(), theme, single);
  expect(frame.width == 480 && frame.height == 270 && frame.frameCount == 1 &&
             frame.png.size() > 100 &&
             std::memcmp(frame.png.data(), pngSig, 8) == 0,
         "playfield preview renders valid PNG at requested resolution");

  // Multi-frame contact sheet.
  PlayfieldPreviewOptions sheetOpts;
  sheetOpts.fromBar = 1.0;
  sheetOpts.toBar = 2.5;
  sheetOpts.step = 0.5;
  sheetOpts.cols = 2;
  sheetOpts.width = 320;
  sheetOpts.height = 180;
  const auto sheet = renderPlayfieldPreview(doc.chart(), theme, sheetOpts);
  expect(sheet.frameCount == 4 && sheet.width == 640 && sheet.height == 360 &&
             std::memcmp(sheet.png.data(), pngSig, 8) == 0,
         "contact sheet composites 2x2 grid of playfield frames");

  // Decode synthetic fixture audio and render annotated 2D timeline.
  const auto cueBytes = resources().read(ResourceId{"test/cue.wav"});
  const auto wave = decodeWaveform(cueBytes);
  expect(!wave.empty() && wave.durationSeconds > 2.0,
         "waveform decodes synthetic fixture audio");

  TimelinePreviewOptions tlOpts;
  tlOpts.fromBar = 0.0;
  tlOpts.toBar = 3.0;
  tlOpts.width = 640;
  tlOpts.height = 720;
  const auto timeline =
      renderTimelinePreview(doc.chart(), &theme, &wave, tlOpts);
  expect(timeline.width == 640 && timeline.height == 720 &&
             std::memcmp(timeline.png.data(), pngSig, 8) == 0,
         "timeline preview renders valid annotated PNG with waveform");

  // Offline audio mix with AutoPlay hitsounds and metronome.
  AudioPreviewOptions audioOpts;
  audioOpts.fromBar = 0.0;
  audioOpts.toBar = 3.0;
  audioOpts.metronome = true;
  const auto mix = renderAudioPreview(doc.chart(), &theme, cueBytes, audioOpts);
  expect(mix.hitEvents == 5 && mix.durationSeconds > 5.0 &&
             mix.wav.size() > 44 && std::memcmp(mix.wav.data(), "RIFF", 4) == 0,
         "offline audio preview mixes song, hitsounds, and metronome to WAV");

  // Spectrogram + onset + 3-lane chart alignment PNG.
  SpectrogramPreviewOptions specOpts;
  specOpts.fromBar = 0.0;
  specOpts.toBar = 3.0;
  specOpts.width = 640;
  specOpts.height = 320;
  const auto specImg =
      renderSpectrogramPreview(cueBytes, &doc.chart(), specOpts);
  expect(specImg.width == 640 && specImg.height == 320 &&
             specImg.png.size() > 200 &&
             std::memcmp(specImg.png.data(), pngSig, 8) == 0,
         "spectrogram preview renders valid PNG with onset and chart overlay");

  return 0;
}
