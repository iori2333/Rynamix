#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <dnx/editor/document.h>

namespace dnx::editor {

enum class DiagnosticSeverity { Error, Warning };

struct ValidationDiagnostic {
  DiagnosticSeverity severity = DiagnosticSeverity::Warning;
  std::string code;
  std::string message;
  std::optional<double> bar;
  std::optional<NoteSide> lane;
  std::vector<NoteId> noteIds;
};

struct BarDensity {
  int bar = 0;
  int noteCount = 0;
  double nps = 0;
};

struct InspectReport {
  std::string song;
  std::string songId;
  std::string mapId;
  std::string difficulty;
  int level = 0;
  float barPerMin = 0;
  float bpm = 0;
  float timeOffset = 0;
  RegionType leftRegion = RegionType::None;
  RegionType rightRegion = RegionType::None;
  std::vector<SideModeSwitch> sideSwitches;
  int totalNotes = 0;
  int combo = 0;
  double lastNoteBar = 0;
  double durationSeconds = 0;
  std::array<int, 3> laneCounts{}; // Center, Left, Right
  std::array<int, 5> typeCounts{}; // Tap, Chain, Hold, Sub, Bar
  double averageNps = 0;
  double peakNps = 0;
  int peakBar = 0;
  std::vector<BarDensity> barDensity;
  std::vector<ValidationDiagnostic> diagnostics;
};

std::vector<ValidationDiagnostic> validateChart(const Chart &chart);
InspectReport inspectChart(const Chart &chart);
bool hasValidationErrors(const std::vector<ValidationDiagnostic> &diagnostics);

} // namespace dnx::editor
