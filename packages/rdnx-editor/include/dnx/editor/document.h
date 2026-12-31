#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <dnx/game/chart_rules.h>
#include <dnx/game/model.h>

namespace dnx::editor {

struct NoteKey {
  NoteSide lane = NoteSide::Center;
  NoteId id = noNote;
  bool operator==(const NoteKey &) const = default;
};

struct LocatedNote {
  NoteSide lane = NoteSide::Center;
  Note note;
  double seconds = 0;
};

struct QueryFilter {
  std::optional<double> fromBar;
  std::optional<double> toBar;
  std::optional<NoteSide> lane;
  std::optional<NoteType> type;
};

struct AddNoteOp {
  NoteSide lane = NoteSide::Center;
  NoteType type = NoteType::Tap;
  float time = 0;
  float position = 0;
  float width = 1;
};

struct AddHoldOp {
  NoteSide lane = NoteSide::Center;
  float time = 0;
  float endTime = 0.25f;
  float position = 0;
  float width = 1;
};

struct UpdateNoteOp {
  NoteId id = noNote;
  std::optional<NoteSide> lane;
  std::optional<NoteSide> targetLane;
  std::optional<NoteType> type;
  std::optional<float> time;
  std::optional<float> position;
  std::optional<float> width;
};

struct DeleteNotesOp {
  std::vector<NoteKey> notes;
  std::vector<NoteId> ids; // Convenience when note IDs are unique across lanes.
};

struct ShiftRangeOp {
  double fromBar = 0;
  double toBar = 0;
  float deltaBars = 0;
  std::vector<NoteSide> lanes; // Empty means all lanes.
};

struct MirrorRangeOp {
  double fromBar = 0;
  double toBar = 0;
  bool swapSides = true;
};

struct QuantizeRangeOp {
  double fromBar = 0;
  double toBar = 0;
  int gridDiv = 16;
  std::vector<NoteSide> lanes; // Empty means all lanes.
};

struct SetMetadataOp {
  std::optional<std::string> song;
  std::optional<std::string> songId;
  std::optional<std::string> mapId;
  std::optional<std::string> difficulty;
  std::optional<int> level;
  std::optional<float> barPerMin;
  std::optional<float> timeOffset;
  std::optional<RegionType> leftRegion;
  std::optional<RegionType> rightRegion;
};

using EditOp =
    std::variant<AddNoteOp, AddHoldOp, UpdateNoteOp, DeleteNotesOp,
                 ShiftRangeOp, MirrorRangeOp, QuantizeRangeOp, SetMetadataOp>;

struct ApplyResult {
  bool ok = false;
  std::string error;
  std::vector<NoteKey> created;
  std::vector<NoteKey> affected;
  std::uint64_t revision = 0;
};

class ChartDocument {
public:
  static constexpr std::size_t maxHistory = 256;

  ChartDocument();
  explicit ChartDocument(Chart chart);

  const Chart &chart() const { return chart_; }
  std::uint64_t revision() const { return revision_; }
  bool dirty() const { return revision_ != savedRevision_; }
  void markSaved() { savedRevision_ = revision_; }

  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  std::size_t undoDepth() const { return undo_.size(); }
  std::size_t redoDepth() const { return redo_.size(); }
  std::string_view nextUndoLabel() const;
  std::string_view nextRedoLabel() const;

  void reset(Chart chart);
  ApplyResult apply(std::span<const EditOp> ops, std::string label = {});
  ApplyResult apply(const EditOp &op, std::string label = {});
  bool undo();
  bool redo();

  std::vector<LocatedNote> query(const QueryFilter &filter = {}) const;
  std::optional<LocatedNote> find(NoteKey key) const;
  std::optional<NoteKey> resolveUniqueId(NoteId id) const;
  int comboCount() const;

private:
  struct HistoryEntry {
    Chart snapshot;
    std::string label;
  };

  Chart chart_;
  std::uint64_t revision_ = 0;
  std::uint64_t savedRevision_ = 0;
  std::vector<HistoryEntry> undo_;
  std::vector<HistoryEntry> redo_;
};

std::vector<Note> &mutableNotesFor(Chart &chart, NoteSide side);
std::string_view laneName(NoteSide side);
std::optional<NoteSide> parseLaneName(std::string_view name);
std::string_view noteTypeName(NoteType type);
std::optional<NoteType> parseNoteTypeName(std::string_view name);
std::string_view regionTypeName(RegionType region);
std::optional<RegionType> parseRegionTypeName(std::string_view name);

} // namespace dnx::editor
