#include <cmath>
#include <cstring>

#include <dnx/editor/document.h>
#include <dnx/editor/protocol.h>
#include <dnx/editor/serializer.h>
#include <dnx/editor/validator.h>
#include <dnx/editor/waveform.h>
#include <dnx/tests/test.h>

namespace {
using namespace dnx;
using namespace dnx::editor;

void documentAndUndoRedo() {
  ChartDocument doc;
  expect(!doc.dirty() && !doc.canUndo() && !doc.canRedo(),
         "fresh document is clean with empty history");

  const auto ops = parseEditOps(nlohmann::json::parse(R"([
    {"op": "set_metadata", "song": "Test Song", "songId": "test_song",
     "mapId": "test_hard", "difficulty": "HARD", "level": 9,
     "bpm": 120, "timeOffset": 0.0, "leftRegion": "pad", "rightRegion": "mixer"},
    {"op": "add_note", "lane": "center", "type": "tap", "time": 1.0, "position": 1.0, "width": 1.0},
    {"op": "add_hold", "lane": "center", "time": 2.0, "endTime": 2.5, "position": 2.0, "width": 1.5},
    {"op": "add_note", "lane": "left", "type": "chain", "time": 1.5, "position": 1.0, "width": 1.0}
  ])"));

  const auto res = doc.apply(ops, "Initial notes");
  expect(res.ok && res.created.size() == 4 && doc.dirty() && doc.canUndo(),
         "batch edit creates tap, hold+sub, and side chain atomically");
  expect(doc.comboCount() == 4 && doc.chart().barPerMin == 30.f,
         "combo counts tap + hold + sub + side chain");

  const NoteId holdId = res.created[1].id;
  const NoteId subId = res.created[2].id;

  // Invalid op inside a batch rolls back the entire transaction cleanly.
  const auto revBefore = doc.revision();
  const auto badOps = parseEditOps(nlohmann::json::parse(R"([
    {"op": "add_note", "lane": "center", "type": "tap", "time": 3.0, "position": 0.0, "width": 1.0},
    {"op": "add_hold", "lane": "center", "time": 4.0, "endTime": 3.5, "position": 0.0, "width": 1.0}
  ])"));
  const auto badRes = doc.apply(badOps, "Should fail");
  expect(!badRes.ok && doc.revision() == revBefore && doc.comboCount() == 4,
         "failed batch rolls back without partial mutation");

  // Updating Hold head syncs Sub position/width and moving lanes moves pair.
  UpdateNoteOp moveHold;
  moveHold.id = holdId;
  moveHold.position = 0.5f;
  moveHold.width = 2.0f;
  moveHold.targetLane = NoteSide::Left;
  const auto moved = doc.apply(moveHold, "Move hold left");
  expect(moved.ok, "moving hold to left lane succeeds");
  const auto foundSub = doc.find({NoteSide::Left, subId});
  expect(foundSub && foundSub->note.position == 0.5f &&
             foundSub->note.width == 2.0f,
         "Sub tail moves and aligns with its Hold head");

  // Mirror flips center positions (5 - pos - width) and swaps Left <-> Right.
  MirrorRangeOp mirror{0.0, 4.0, true};
  expect(doc.apply(mirror, "Mirror").ok, "mirror succeeds");
  const auto centerTap = doc.query({0.9, 1.1, NoteSide::Center, NoteType::Tap});
  expect(centerTap.size() == 1 &&
             std::abs(centerTap[0].note.position - 3.0f) < 1e-5f,
         "center tap mirrors from 1.0 (w=1) to 3.0");
  expect(doc.chart().notesLeft.empty() && doc.chart().notesRight.size() == 3,
         "mirror swaps left lane notes to right lane");

  // Undo & Redo restore exact states.
  expect(doc.undo() && doc.chart().notesLeft.size() == 3 &&
             doc.chart().notesRight.empty(),
         "undo restores pre-mirror lanes");
  expect(doc.redo() && doc.chart().notesRight.size() == 3,
         "redo reapplies mirror");

  // Deleting Sub cascades deletion to its parent Hold.
  DeleteNotesOp delSub;
  delSub.ids.push_back(subId);
  expect(doc.apply(delSub, "Delete hold via sub").ok && doc.comboCount() == 2,
         "deleting Sub removes both Hold and Sub");

  // Quantize snaps off-grid notes while preserving Hold duration.
  AddHoldOp offGrid{NoteSide::Center, 3.02f, 3.04f, 1.0f, 1.0f};
  expect(doc.apply(offGrid, "Add tight hold").ok, "add tight hold");
  QuantizeRangeOp quant{3.0, 3.2, 8, {NoteSide::Center}};
  expect(doc.apply(quant, "Quantize").ok, "quantize succeeds");
  const auto qNotes = doc.query({2.9, 3.5, NoteSide::Center, std::nullopt});
  expect(qNotes.size() == 2 && qNotes[1].note.time > qNotes[0].note.time,
         "quantize keeps Hold tail strictly after head");
}

void validationAndInspect() {
  Chart bad;
  bad.songName = "Broken";
  bad.songId = "broken";
  bad.mapId = "broken_map";
  bad.difficulty = "NORMAL";
  bad.level = 5;
  bad.barPerMin = 30.f;
  bad.leftRegion = RegionType::None;
  bad.rightRegion = RegionType::Mixer;
  bad.notes = {
      {NoteId{0}, NoteType::Hold, 1.0f, 1.0f, 1.0f, NoteId{99}}, // dangling sub
      {NoteId{1}, NoteType::Sub, 1.5f, 1.0f, 1.0f, noNote},      // orphan sub
      {NoteId{2}, NoteType::Tap, 2.0f, 1.0f, 1.0f, noNote},
      {NoteId{3}, NoteType::Tap, 2.0f, 1.2f, 1.0f, noNote}, // overlap
  };
  bad.notesLeft = {{NoteId{0}, NoteType::Tap, 1.0f, 1.0f, 1.0f, noNote}};
  bad.notesRight = {
      {NoteId{0}, NoteType::Tap, 1.5f, 2.0f, 1.0f, noNote}, // invalid on Mixer
  };

  const auto report = inspectChart(bad);
  expect(hasValidationErrors(report.diagnostics),
         "validator flags dangling/orphan Hold-Sub errors");
  const auto hasCode = [&](std::string_view code) {
    return std::ranges::any_of(report.diagnostics,
                               [&](const auto &d) { return d.code == code; });
  };
  expect(hasCode("hold_dangling_sub") && hasCode("orphan_sub") &&
             hasCode("overlapping_notes") &&
             hasCode("notes_on_disabled_side") &&
             hasCode("non_chain_on_mixer_lane"),
         "validator reports all expected diagnostic codes");

  // Explicit Pad allows Chain for community-chart compatibility, but warns and
  // recommends Auto mode instead.
  ChartDocument padDoc;
  SetMetadataOp padMeta;
  padMeta.leftRegion = RegionType::Pad;
  padDoc.apply(padMeta, "Explicit Pad");
  padDoc.apply(AddNoteOp{NoteSide::Left, NoteType::Tap, 1.0f, 1.0f, 1.0f});
  padDoc.apply(AddNoteOp{NoteSide::Left, NoteType::Chain, 1.05f, 3.0f, 1.0f});
  const auto padReport = inspectChart(padDoc.chart());
  expect(!hasValidationErrors(padReport.diagnostics) &&
             std::ranges::any_of(padReport.diagnostics,
                                 [](const auto &d) {
                                   return d.code == "chain_on_pad_lane" &&
                                          d.severity ==
                                              DiagnosticSeverity::Warning;
                                 }),
         "explicit Pad lane warns on Chain notes and suggests Auto mode");

  // Round-trip serialization preserves every field cleanly (Auto omitted,
  // explicit Pad/Mixer/None preserved).
  ChartDocument validDoc;
  validDoc.apply(AddNoteOp{NoteSide::Center, NoteType::Tap, 1.0f, 2.0f, 1.0f});
  const auto text = serializeChart(validDoc.chart());
  const auto reparsed = parseChartBytes(
      {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
  expect(reparsed.songName == validDoc.chart().songName &&
             reparsed.leftRegion == RegionType::Auto &&
             reparsed.rightRegion == RegionType::Auto &&
             reparsed.notes.size() == 1 && reparsed.notes[0].position == 2.0f,
         "serializeChart -> parseChartBytes round-trips cleanly");

  // Auto mode: note-driven side switching & tight switch gap warning.
  ChartDocument
      dynDoc; // default 30 barPerMin (2.0s/bar), Left=Auto, Right=Auto
  dynDoc.apply(AddNoteOp{NoteSide::Left, NoteType::Tap, 1.0f, 1.0f, 1.0f});
  dynDoc.apply(AddNoteOp{NoteSide::Left, NoteType::Chain, 2.0f, 1.0f, 1.0f});
  dynDoc.apply(
      AddNoteOp{NoteSide::Left, NoteType::Tap, 2.1f, 1.0f, 1.0f}); // 0.2s gap!
  expect(dynDoc.chart().regionAt(NoteSide::Left, 1.0) == RegionType::Pad &&
             dynDoc.chart().regionAt(NoteSide::Left, 2.0) ==
                 RegionType::Mixer &&
             dynDoc.chart().regionAt(NoteSide::Left, 2.1) == RegionType::Pad &&
             dynDoc.chart().sideSwitches(NoteSide::Left).size() == 2,
         "Auto side lane derives Pad <-> Mixer transitions from notes");

  const auto dynReport = inspectChart(dynDoc.chart());
  const auto hasDynCode = [&](std::string_view code) {
    return std::ranges::any_of(dynReport.diagnostics,
                               [&](const auto &d) { return d.code == code; });
  };
  expect(!hasValidationErrors(dynReport.diagnostics) &&
             hasDynCode("tight_side_mode_switch"),
         "validator warns when Auto Chain <-> Tap gap is shorter than switch "
         "transition");

  // Chain placed inside an active side Hold in Auto mode is an error.
  dynDoc.apply(AddHoldOp{NoteSide::Right, 4.0f, 5.0f, 1.0f, 1.0f});
  dynDoc.apply(AddNoteOp{NoteSide::Right, NoteType::Chain, 4.5f, 1.0f, 1.0f});
  const auto conflictReport = inspectChart(dynDoc.chart());
  expect(std::ranges::any_of(conflictReport.diagnostics,
                             [](const auto &d) {
                               return d.code == "conflicting_side_note_types" &&
                                      d.severity == DiagnosticSeverity::Error;
                             }),
         "validator rejects Chain falling inside an active side Hold in Auto");
}

void encodersAndWaveform() {
  // Waveform peaks.
  std::vector<float> pcm(800 * 2, 0.f);
  pcm[100 * 2] = 0.75f;
  pcm[100 * 2 + 1] = 0.75f;
  pcm[101 * 2] = -0.5f;
  pcm[101 * 2 + 1] = -0.5f;
  const auto wave = buildWaveform(pcm, 800, 2, 10);
  expect(!wave.empty() && wave.buckets.size() == 10, "waveform bucket count");
  const auto peak = wave.peakAtSeconds(0.125);
  near(peak.max, 0.75, 1e-5, "waveform captures positive peak");
  near(peak.min, -0.5, 1e-5, "waveform captures negative peak");

  // WAV header sanity.
  const auto wav = encodeWav16(pcm, 48000, 2);
  expect(wav.size() == 44 + pcm.size() * 2 &&
             std::memcmp(wav.data(), "RIFF", 4) == 0 &&
             std::memcmp(wav.data() + 8, "WAVE", 4) == 0,
         "WAV encoder emits standard RIFF/WAVE PCM header");

  // PNG signature and chunk structure.
  std::vector<std::uint8_t> rgba(4 * 4 * 4, 200);
  const auto png = encodePngRgba(rgba, 4, 4);
  const std::uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  expect(png.size() > 64 && std::memcmp(png.data(), sig, 8) == 0 &&
             std::memcmp(png.data() + 12, "IHDR", 4) == 0,
         "PNG encoder emits valid PNG signature and IHDR");

  // Standalone song ZIP archive.
  ChartDocument doc;
  doc.apply(AddNoteOp{NoteSide::Center, NoteType::Tap, 1.0f, 1.5f, 1.0f});
  SongExportSpec spec;
  spec.id = "demo_song";
  spec.name = "Demo Song";
  spec.author = "Tester";
  spec.bpm = 120.f;
  spec.durationSeconds = 10.0;
  spec.audioName = "audio.wav";
  spec.audioBytes = wav;
  spec.charts.push_back({"normal", "maps/normal.json", doc.chart()});
  const auto zip = buildStandaloneSongZip(spec);
  expect(zip.size() > 100 && std::memcmp(zip.data(), "PK\x03\x04", 4) == 0,
         "standalone song ZIP starts with PK local header");
}
} // namespace

int testMain() {
  documentAndUndoRedo();
  validationAndInspect();
  encodersAndWaveform();
  return 0;
}
