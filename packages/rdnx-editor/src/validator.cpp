#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_map>
#include <utility>

#include <dnx/editor/validator.h>

namespace dnx::editor {
namespace {

bool isJudged(NoteType type) {
  return type == NoteType::Tap || type == NoteType::Chain ||
         type == NoteType::Hold || type == NoteType::Sub;
}

bool validSegmentId(std::string_view s) {
  if (s.empty()) {
    return false;
  }
  for (const char c : s) {
    if (c == '/' || c == '\\' || c == ':' || c == '\0') {
      return false;
    }
  }
  return s != "." && s != "..";
}

} // namespace

std::vector<ValidationDiagnostic> validateChart(const Chart &chart) {
  std::vector<ValidationDiagnostic> diags;
  const auto add = [&](DiagnosticSeverity sev, std::string code,
                       std::string msg,
                       std::optional<double> bar = std::nullopt,
                       std::optional<NoteSide> lane = std::nullopt,
                       std::vector<NoteId> ids = {}) {
    diags.push_back(
        {sev, std::move(code), std::move(msg), bar, lane, std::move(ids)});
  };

  if (chart.songName.empty()) {
    add(DiagnosticSeverity::Error, "empty_song", "Chart song title is empty");
  }
  if (!validSegmentId(chart.songId)) {
    add(DiagnosticSeverity::Error, "invalid_song_id",
        "Chart songId must be a valid non-empty path segment");
  }
  if (chart.mapId.empty()) {
    add(DiagnosticSeverity::Error, "empty_map_id", "Chart mapId is empty");
  }
  if (chart.difficulty.empty()) {
    add(DiagnosticSeverity::Error, "empty_difficulty",
        "Chart difficulty is empty");
  }
  if (chart.level < 0) {
    add(DiagnosticSeverity::Error, "negative_level",
        "Chart level must be non-negative");
  }
  if (!std::isfinite(chart.barPerMin) || !(chart.barPerMin > 0.f)) {
    add(DiagnosticSeverity::Error, "invalid_bpm",
        "Chart barPerMin must be a positive finite number");
  }
  if (!std::isfinite(chart.timeOffset)) {
    add(DiagnosticSeverity::Error, "invalid_offset",
        "Chart timeOffset must be finite");
  }

  for (const auto side : noteSides) {
    const auto notes = notesFor(chart, side);
    if ((side == NoteSide::Left && chart.leftRegion == RegionType::None &&
         !notes.empty()) ||
        (side == NoteSide::Right && chart.rightRegion == RegionType::None &&
         !notes.empty())) {
      add(DiagnosticSeverity::Warning, "notes_on_disabled_side",
          std::format("Lane {} has {} notes while its region is None",
                      laneName(side), notes.size()),
          std::nullopt, side);
    }

    const RegionType sideRegion = side == NoteSide::Left    ? chart.leftRegion
                                  : side == NoteSide::Right ? chart.rightRegion
                                                            : RegionType::Pad;

    std::unordered_map<int, std::size_t> idToIndex;
    idToIndex.reserve(notes.size());
    std::unordered_map<int, int> subReferenceCount;

    for (std::size_t i = 0; i < notes.size(); ++i) {
      const auto &note = notes[i];
      const int rawId = std::to_underlying(note.id);
      if (!idToIndex.emplace(rawId, i).second) {
        add(DiagnosticSeverity::Error, "duplicate_note_id",
            std::format("Duplicate note ID {} on lane {}", rawId,
                        laneName(side)),
            note.time, side, {note.id});
      }
      if (!std::isfinite(note.time) || !std::isfinite(note.position) ||
          !std::isfinite(note.width)) {
        add(DiagnosticSeverity::Error, "non_finite_note",
            std::format("Note {} has non-finite coordinates", rawId), note.time,
            side, {note.id});
        continue;
      }
      if (note.type != NoteType::Bar && !(note.width > 0.f)) {
        add(DiagnosticSeverity::Error, "non_positive_width",
            std::format("Note {} width must be positive", rawId), note.time,
            side, {note.id});
      }
      if (note.type != NoteType::Bar &&
          (note.position < -0.5f || note.position + note.width > 5.5f)) {
        add(DiagnosticSeverity::Warning, "position_out_of_bounds",
            std::format("Note {} spans [{:.2f}, {:.2f}] outside [0, 5]", rawId,
                        note.position, note.position + note.width),
            note.time, side, {note.id});
      }
      if (side != NoteSide::Center && sideRegion == RegionType::Mixer &&
          isJudged(note.type) && note.type != NoteType::Chain) {
        add(DiagnosticSeverity::Error, "non_chain_on_mixer_lane",
            std::format("{} note {} is invalid on Mixer lane {} (Mixer lanes "
                        "only accept Chain notes)",
                        noteTypeName(note.type), rawId, laneName(side)),
            note.time, side, {note.id});
      }
    }

    // Validate Hold <-> Sub references.
    for (const auto &note : notes) {
      const int rawId = std::to_underlying(note.id);
      if (note.type == NoteType::Hold) {
        if (note.subId == noNote) {
          add(DiagnosticSeverity::Error, "hold_missing_sub",
              std::format("Hold note {} has m_subId = -1", rawId), note.time,
              side, {note.id});
          continue;
        }
        const int subRaw = std::to_underlying(note.subId);
        const auto it = idToIndex.find(subRaw);
        if (it == idToIndex.end()) {
          add(DiagnosticSeverity::Error, "hold_dangling_sub",
              std::format("Hold note {} references missing Sub {}", rawId,
                          subRaw),
              note.time, side, {note.id, note.subId});
          continue;
        }
        const auto &sub = notes[it->second];
        if (sub.type != NoteType::Sub) {
          add(DiagnosticSeverity::Error, "hold_invalid_sub_type",
              std::format("Hold note {} references note {} which is not Sub",
                          rawId, subRaw),
              note.time, side, {note.id, sub.id});
        } else {
          ++subReferenceCount[subRaw];
          if (!(sub.time > note.time)) {
            add(DiagnosticSeverity::Error, "hold_non_positive_duration",
                std::format("Hold {} (bar {:.3f}) ends at or before Sub {} "
                            "(bar {:.3f})",
                            rawId, note.time, subRaw, sub.time),
                note.time, side, {note.id, sub.id});
          }
        }
      } else if (note.subId != noNote) {
        add(DiagnosticSeverity::Warning, "unexpected_sub_id",
            std::format("Non-Hold note {} has non-empty m_subId {}", rawId,
                        std::to_underlying(note.subId)),
            note.time, side, {note.id});
      }
    }

    for (const auto &note : notes) {
      if (note.type == NoteType::Sub) {
        const int rawId = std::to_underlying(note.id);
        const int refs = subReferenceCount[rawId];
        if (refs == 0) {
          add(DiagnosticSeverity::Error, "orphan_sub",
              std::format("Sub note {} is not referenced by any Hold", rawId),
              note.time, side, {note.id});
        } else if (refs > 1) {
          add(DiagnosticSeverity::Error, "shared_sub",
              std::format("Sub note {} is referenced by {} Holds", rawId, refs),
              note.time, side, {note.id});
        }
      }
    }

    // Detect overlapping notes at identical timestamps on the same lane.
    for (std::size_t i = 0; i < notes.size(); ++i) {
      if (!isJudged(notes[i].type)) {
        continue;
      }
      for (std::size_t j = i + 1; j < notes.size(); ++j) {
        if (!isJudged(notes[j].type)) {
          continue;
        }
        if (std::abs(notes[j].time - notes[i].time) > 1e-4f) {
          if (notes[j].time > notes[i].time) {
            break;
          }
          continue;
        }
        const float a0 = notes[i].position;
        const float a1 = notes[i].position + notes[i].width;
        const float b0 = notes[j].position;
        const float b1 = notes[j].position + notes[j].width;
        if (std::min(a1, b1) - std::max(a0, b0) > 0.05f) {
          add(DiagnosticSeverity::Warning, "overlapping_notes",
              std::format("Notes {} and {} overlap at bar {:.3f} on lane {}",
                          std::to_underlying(notes[i].id),
                          std::to_underlying(notes[j].id), notes[i].time,
                          laneName(side)),
              notes[i].time, side, {notes[i].id, notes[j].id});
        }
      }
    }
  }

  return diags;
}

bool hasValidationErrors(const std::vector<ValidationDiagnostic> &diagnostics) {
  return std::ranges::any_of(diagnostics, [](const auto &d) {
    return d.severity == DiagnosticSeverity::Error;
  });
}

InspectReport inspectChart(const Chart &chart) {
  InspectReport report;
  report.song = chart.songName;
  report.songId = chart.songId;
  report.mapId = chart.mapId;
  report.difficulty = chart.difficulty;
  report.level = chart.level;
  report.barPerMin = chart.barPerMin;
  report.bpm = chart.barPerMin > 0.f ? chart.barPerMin * 4.f : chart.bpm;
  report.timeOffset = chart.timeOffset;
  report.leftRegion = chart.leftRegion;
  report.rightRegion = chart.rightRegion;
  report.diagnostics = validateChart(chart);

  int maxBar = -1;
  double firstJudgedBar = 0;
  double lastJudgedBar = 0;
  bool hasJudged = false;
  std::unordered_map<int, int> perBar;

  for (const auto side : noteSides) {
    const auto notes = notesFor(chart, side);
    report.laneCounts[static_cast<std::size_t>(side)] =
        static_cast<int>(notes.size());
    report.totalNotes += static_cast<int>(notes.size());

    const bool activeSide =
        !((side == NoteSide::Left && chart.leftRegion == RegionType::None) ||
          (side == NoteSide::Right && chart.rightRegion == RegionType::None));

    for (const auto &note : notes) {
      const int typeIdx = static_cast<int>(note.type);
      if (typeIdx >= 0 &&
          typeIdx < static_cast<int>(report.typeCounts.size())) {
        ++report.typeCounts[static_cast<std::size_t>(typeIdx)];
      }
      if (activeSide && isJudged(note.type)) {
        ++report.combo;
        const int barIdx = static_cast<int>(std::floor(note.time));
        ++perBar[barIdx];
        maxBar = std::max(maxBar, barIdx);
        if (!hasJudged) {
          firstJudgedBar = note.time;
          lastJudgedBar = note.time;
          hasJudged = true;
        } else {
          firstJudgedBar = std::min<double>(firstJudgedBar, note.time);
          lastJudgedBar = std::max<double>(lastJudgedBar, note.time);
        }
      }
    }
  }

  report.lastNoteBar = chart.lastNoteTime();
  const double barSec = chart.barDurationSeconds();
  if (barSec > 0.0) {
    report.durationSeconds =
        std::max(0.0, audioSeconds(report.lastNoteBar, chart));
  }

  if (maxBar >= 0 && barSec > 0.0) {
    report.barDensity.reserve(static_cast<std::size_t>(maxBar + 1));
    for (int bar = 0; bar <= maxBar; ++bar) {
      const int count = perBar.contains(bar) ? perBar[bar] : 0;
      const double nps = count / barSec;
      report.barDensity.push_back({bar, count, nps});
      if (nps > report.peakNps) {
        report.peakNps = nps;
        report.peakBar = bar;
      }
    }
    const double activeSpanSec =
        std::max(barSec, (lastJudgedBar - firstJudgedBar) * barSec);
    report.averageNps = report.combo / activeSpanSec;
  }

  return report;
}

} // namespace dnx::editor
