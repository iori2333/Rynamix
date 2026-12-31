#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include <dnx/editor/document.h>

namespace dnx::editor {
namespace {

bool isJudgedType(NoteType type) {
  return type == NoteType::Tap || type == NoteType::Chain ||
         type == NoteType::Hold || type == NoteType::Sub;
}

bool laneSelected(const std::vector<NoteSide> &lanes, NoteSide side) {
  return lanes.empty() || std::ranges::find(lanes, side) != lanes.end();
}

NoteId allocateNoteId(const Chart &chart) {
  int maxId = -1;
  for (const auto side : noteSides) {
    for (const auto &note : notesFor(chart, side)) {
      maxId = std::max(maxId, std::to_underlying(note.id));
    }
  }
  return NoteId{maxId + 1};
}

void sortLane(std::vector<Note> &notes) {
  std::ranges::stable_sort(notes, [](const Note &a, const Note &b) {
    if (a.time != b.time) {
      return a.time < b.time;
    }
    if (a.position != b.position) {
      return a.position < b.position;
    }
    return std::to_underlying(a.id) < std::to_underlying(b.id);
  });
}

struct NoteLocation {
  NoteSide lane;
  std::size_t index;
};

std::optional<NoteLocation> locateNote(const Chart &chart, NoteId id,
                                       std::optional<NoteSide> lane,
                                       std::string &error) {
  if (lane) {
    const auto notes = notesFor(chart, *lane);
    const auto it = std::ranges::find(notes, id, &Note::id);
    if (it == notes.end()) {
      error = std::format("Note {} not found on lane {}",
                          std::to_underlying(id), laneName(*lane));
      return std::nullopt;
    }
    return NoteLocation{*lane, static_cast<std::size_t>(it - notes.begin())};
  }

  std::optional<NoteLocation> found;
  for (const auto side : noteSides) {
    const auto notes = notesFor(chart, side);
    const auto it = std::ranges::find(notes, id, &Note::id);
    if (it != notes.end()) {
      if (found) {
        error = std::format(
            "Note ID {} exists on multiple lanes; specify 'lane' explicitly",
            std::to_underlying(id));
        return std::nullopt;
      }
      found = NoteLocation{side, static_cast<std::size_t>(it - notes.begin())};
    }
  }
  if (!found) {
    error = std::format("Note {} not found", std::to_underlying(id));
  }
  return found;
}

std::optional<std::size_t> findHoldForSub(std::span<const Note> notes,
                                          NoteId subId) {
  for (std::size_t i = 0; i < notes.size(); ++i) {
    if (notes[i].type == NoteType::Hold && notes[i].subId == subId) {
      return i;
    }
  }
  return std::nullopt;
}

bool applySingleOp(Chart &chart, const EditOp &op,
                   std::vector<NoteKey> &created,
                   std::vector<NoteKey> &affected, std::string &error) {
  if (const auto *add = std::get_if<AddNoteOp>(&op)) {
    if (!std::isfinite(add->time) || !std::isfinite(add->position) ||
        !std::isfinite(add->width)) {
      error = "Note time, position, and width must be finite numbers";
      return false;
    }
    if (add->type == NoteType::Hold || add->type == NoteType::Sub) {
      error = "Use add_hold to create Hold/Sub note pairs";
      return false;
    }
    if (add->type != NoteType::Bar && !(add->width > 0.f)) {
      error = "Note width must be positive";
      return false;
    }
    const NoteId id = allocateNoteId(chart);
    auto &lane = mutableNotesFor(chart, add->lane);
    lane.push_back(
        {id, add->type, add->time, add->position, add->width, noNote});
    sortLane(lane);
    const NoteKey key{add->lane, id};
    created.push_back(key);
    affected.push_back(key);
    return true;
  }

  if (const auto *hold = std::get_if<AddHoldOp>(&op)) {
    if (!std::isfinite(hold->time) || !std::isfinite(hold->endTime) ||
        !std::isfinite(hold->position) || !std::isfinite(hold->width)) {
      error = "Hold coordinates must be finite numbers";
      return false;
    }
    if (!(hold->endTime > hold->time)) {
      error = "Hold endTime must be strictly greater than time";
      return false;
    }
    if (!(hold->width > 0.f)) {
      error = "Hold width must be positive";
      return false;
    }
    const NoteId headId = allocateNoteId(chart);
    const NoteId subId{std::to_underlying(headId) + 1};
    auto &lane = mutableNotesFor(chart, hold->lane);
    lane.push_back({headId, NoteType::Hold, hold->time, hold->position,
                    hold->width, subId});
    lane.push_back({subId, NoteType::Sub, hold->endTime, hold->position,
                    hold->width, noNote});
    sortLane(lane);
    created.push_back({hold->lane, headId});
    created.push_back({hold->lane, subId});
    affected.push_back({hold->lane, headId});
    affected.push_back({hold->lane, subId});
    return true;
  }

  if (const auto *upd = std::get_if<UpdateNoteOp>(&op)) {
    const auto loc = locateNote(chart, upd->id, upd->lane, error);
    if (!loc) {
      return false;
    }
    const NoteSide srcSide = loc->lane;
    const NoteSide dstSide = upd->targetLane.value_or(srcSide);
    auto &srcNotes = mutableNotesFor(chart, srcSide);
    Note note = srcNotes[loc->index];

    if (upd->type && *upd->type != note.type) {
      if (note.type == NoteType::Hold || note.type == NoteType::Sub ||
          *upd->type == NoteType::Hold || *upd->type == NoteType::Sub) {
        error = "Cannot convert between Hold/Sub and non-Hold note types";
        return false;
      }
      note.type = *upd->type;
    }
    if (upd->time) {
      if (!std::isfinite(*upd->time)) {
        error = "Note time must be finite";
        return false;
      }
      note.time = *upd->time;
    }
    if (upd->position) {
      if (!std::isfinite(*upd->position)) {
        error = "Note position must be finite";
        return false;
      }
      note.position = *upd->position;
    }
    if (upd->width) {
      if (!std::isfinite(*upd->width) ||
          (note.type != NoteType::Bar && !(*upd->width > 0.f))) {
        error = "Note width must be positive and finite";
        return false;
      }
      note.width = *upd->width;
    }

    // Preserve Hold <-> Sub invariants (ordering, lateral alignment, same
    // lane).
    if (note.type == NoteType::Hold && note.subId != noNote) {
      const auto subIt = std::ranges::find(srcNotes, note.subId, &Note::id);
      if (subIt != srcNotes.end()) {
        if (!(subIt->time > note.time)) {
          error = "Hold head time must stay earlier than its Sub tail time";
          return false;
        }
        subIt->position = note.position;
        subIt->width = note.width;
        affected.push_back({dstSide, subIt->id});
      }
    } else if (note.type == NoteType::Sub) {
      if (const auto headIdx = findHoldForSub(srcNotes, note.id)) {
        auto &head = srcNotes[*headIdx];
        if (!(note.time > head.time)) {
          error = "Sub tail time must stay later than its Hold head time";
          return false;
        }
        head.position = note.position;
        head.width = note.width;
        affected.push_back({dstSide, head.id});
      }
    }

    if (dstSide == srcSide) {
      srcNotes[loc->index] = note;
      sortLane(srcNotes);
      affected.push_back({dstSide, note.id});
      return true;
    }

    // Moving across lanes: move linked Hold/Sub pair together so links stay
    // valid.
    std::vector<Note> moved;
    moved.push_back(note);
    std::vector<NoteId> removeIds{note.id};
    if (note.type == NoteType::Hold && note.subId != noNote) {
      const auto subIt = std::ranges::find(srcNotes, note.subId, &Note::id);
      if (subIt != srcNotes.end()) {
        moved.push_back(*subIt);
        removeIds.push_back(subIt->id);
      }
    } else if (note.type == NoteType::Sub) {
      if (const auto headIdx = findHoldForSub(srcNotes, note.id)) {
        moved.push_back(srcNotes[*headIdx]);
        removeIds.push_back(srcNotes[*headIdx].id);
      }
    }
    auto &dstNotes = mutableNotesFor(chart, dstSide);
    for (const auto &item : moved) {
      if (std::ranges::find(dstNotes, item.id, &Note::id) != dstNotes.end()) {
        error = std::format("Target lane {} already contains note ID {}",
                            laneName(dstSide), std::to_underlying(item.id));
        return false;
      }
    }
    std::erase_if(srcNotes, [&](const Note &n) {
      return std::ranges::find(removeIds, n.id) != removeIds.end();
    });
    for (const auto &item : moved) {
      dstNotes.push_back(item);
      affected.push_back({dstSide, item.id});
    }
    sortLane(dstNotes);
    return true;
  }

  if (const auto *del = std::get_if<DeleteNotesOp>(&op)) {
    std::vector<NoteKey> targets = del->notes;
    for (const auto id : del->ids) {
      const auto loc = locateNote(chart, id, std::nullopt, error);
      if (!loc) {
        return false;
      }
      targets.push_back({loc->lane, id});
    }
    if (targets.empty()) {
      return true;
    }

    // Expand targets to cascade Hold <-> Sub pairs on the same lane.
    std::vector<NoteKey> expanded;
    const auto addUnique = [&](NoteKey key) {
      if (std::ranges::find(expanded, key) == expanded.end()) {
        expanded.push_back(key);
      }
    };
    for (const auto &key : targets) {
      const auto loc = locateNote(chart, key.id, key.lane, error);
      if (!loc) {
        return false;
      }
      const auto &notes = notesFor(chart, loc->lane);
      const auto &note = notes[loc->index];
      addUnique({loc->lane, note.id});
      if (note.type == NoteType::Hold && note.subId != noNote) {
        addUnique({loc->lane, note.subId});
      } else if (note.type == NoteType::Sub) {
        if (const auto headIdx = findHoldForSub(notes, note.id)) {
          addUnique({loc->lane, notes[*headIdx].id});
        }
      }
    }
    for (const auto side : noteSides) {
      auto &notes = mutableNotesFor(chart, side);
      std::erase_if(notes, [&](const Note &n) {
        const NoteKey k{side, n.id};
        if (std::ranges::find(expanded, k) != expanded.end()) {
          affected.push_back(k);
          return true;
        }
        return false;
      });
    }
    return true;
  }

  if (const auto *shift = std::get_if<ShiftRangeOp>(&op)) {
    if (!std::isfinite(shift->fromBar) || !std::isfinite(shift->toBar) ||
        !std::isfinite(shift->deltaBars) || shift->toBar < shift->fromBar) {
      error = "Invalid shift_range parameters";
      return false;
    }
    for (const auto side : noteSides) {
      if (!laneSelected(shift->lanes, side)) {
        continue;
      }
      auto &notes = mutableNotesFor(chart, side);
      std::vector<bool> selected(notes.size(), false);
      for (std::size_t i = 0; i < notes.size(); ++i) {
        if (notes[i].time >= shift->fromBar && notes[i].time <= shift->toBar) {
          selected[i] = true;
        }
      }
      // Keep Hold head and Sub tail moving together when head is in range.
      for (std::size_t i = 0; i < notes.size(); ++i) {
        if (selected[i] && notes[i].type == NoteType::Hold &&
            notes[i].subId != noNote) {
          const auto it = std::ranges::find(notes, notes[i].subId, &Note::id);
          if (it != notes.end()) {
            selected[static_cast<std::size_t>(it - notes.begin())] = true;
          }
        }
      }
      for (std::size_t i = 0; i < notes.size(); ++i) {
        if (selected[i]) {
          notes[i].time += shift->deltaBars;
          affected.push_back({side, notes[i].id});
        }
      }
      sortLane(notes);
    }
    return true;
  }

  if (const auto *mirror = std::get_if<MirrorRangeOp>(&op)) {
    if (!std::isfinite(mirror->fromBar) || !std::isfinite(mirror->toBar) ||
        mirror->toBar < mirror->fromBar) {
      error = "Invalid mirror_range parameters";
      return false;
    }
    // Mirror center notes around 5.0 (matching prepareChart in
    // chart_rules.cpp).
    for (auto &note : chart.notes) {
      if (note.time >= mirror->fromBar && note.time <= mirror->toBar) {
        note.position = 5.f - note.position - note.width;
        affected.push_back({NoteSide::Center, note.id});
      }
    }
    if (mirror->swapSides) {
      std::vector<Note> leftMove, rightMove;
      const auto extract = [&](std::vector<Note> &src, std::vector<Note> &dst) {
        std::vector<NoteId> ids;
        for (const auto &n : src) {
          if (n.time >= mirror->fromBar && n.time <= mirror->toBar) {
            ids.push_back(n.id);
            if (n.type == NoteType::Hold && n.subId != noNote) {
              ids.push_back(n.subId);
            }
          }
        }
        std::erase_if(src, [&](const Note &n) {
          if (std::ranges::find(ids, n.id) != ids.end()) {
            dst.push_back(n);
            return true;
          }
          return false;
        });
      };
      extract(chart.notesLeft, leftMove);
      extract(chart.notesRight, rightMove);
      for (const auto &n : leftMove) {
        chart.notesRight.push_back(n);
        affected.push_back({NoteSide::Right, n.id});
      }
      for (const auto &n : rightMove) {
        chart.notesLeft.push_back(n);
        affected.push_back({NoteSide::Left, n.id});
      }
      sortLane(chart.notesLeft);
      sortLane(chart.notesRight);
    }
    return true;
  }

  if (const auto *quant = std::get_if<QuantizeRangeOp>(&op)) {
    if (!std::isfinite(quant->fromBar) || !std::isfinite(quant->toBar) ||
        quant->toBar < quant->fromBar || quant->gridDiv <= 0 ||
        quant->gridDiv > 192) {
      error = "Invalid quantize_range parameters";
      return false;
    }
    const double step = 1.0 / quant->gridDiv;
    for (const auto side : noteSides) {
      if (!laneSelected(quant->lanes, side)) {
        continue;
      }
      auto &notes = mutableNotesFor(chart, side);
      for (auto &note : notes) {
        if (note.time >= quant->fromBar && note.time <= quant->toBar) {
          const float snapped =
              static_cast<float>(std::round(note.time / step) * step);
          if (snapped != note.time) {
            note.time = snapped;
            affected.push_back({side, note.id});
          }
        }
      }
      // Guarantee Hold tails remain strictly after their heads after snapping.
      for (auto &note : notes) {
        if (note.type == NoteType::Hold && note.subId != noNote) {
          const auto it = std::ranges::find(notes, note.subId, &Note::id);
          if (it != notes.end() && !(it->time > note.time)) {
            it->time = note.time + static_cast<float>(step);
            affected.push_back({side, it->id});
          }
        }
      }
      sortLane(notes);
    }
    return true;
  }

  if (const auto *meta = std::get_if<SetMetadataOp>(&op)) {
    if (meta->barPerMin &&
        (!std::isfinite(*meta->barPerMin) || !(*meta->barPerMin > 0.f))) {
      error = "barPerMin must be a positive finite number";
      return false;
    }
    if (meta->timeOffset && !std::isfinite(*meta->timeOffset)) {
      error = "timeOffset must be a finite number";
      return false;
    }
    if (meta->level && *meta->level < 0) {
      error = "level must be non-negative";
      return false;
    }
    if (meta->song) {
      chart.songName = *meta->song;
    }
    if (meta->songId) {
      chart.songId = *meta->songId;
    }
    if (meta->mapId) {
      chart.mapId = *meta->mapId;
    }
    if (meta->difficulty) {
      chart.difficulty = std::string(canonicalDifficulty(*meta->difficulty));
    }
    if (meta->level) {
      chart.level = *meta->level;
    }
    if (meta->barPerMin) {
      chart.barPerMin = *meta->barPerMin;
      chart.bpm = chart.barPerMin * 4.f;
    }
    if (meta->timeOffset) {
      chart.timeOffset = *meta->timeOffset;
    }
    if (meta->leftRegion) {
      chart.leftRegion = *meta->leftRegion;
    }
    if (meta->rightRegion) {
      chart.rightRegion = *meta->rightRegion;
    }
    return true;
  }

  error = "Unknown edit operation";
  return false;
}

} // namespace

ChartDocument::ChartDocument() {
  chart_.songName = "Untitled";
  chart_.songId = "untitled";
  chart_.mapId = "untitled_normal";
  chart_.difficulty = "NORMAL";
  chart_.level = 1;
  chart_.barPerMin = 30.f;
  chart_.bpm = 120.f;
  chart_.timeOffset = 0.f;
  chart_.leftRegion = RegionType::Auto;
  chart_.rightRegion = RegionType::Auto;
}

ChartDocument::ChartDocument(Chart chart) : chart_(std::move(chart)) {
  if (chart_.bpm <= 0.f && chart_.barPerMin > 0.f) {
    chart_.bpm = chart_.barPerMin * 4.f;
  }
}

void ChartDocument::reset(Chart chart) {
  chart_ = std::move(chart);
  if (chart_.bpm <= 0.f && chart_.barPerMin > 0.f) {
    chart_.bpm = chart_.barPerMin * 4.f;
  }
  undo_.clear();
  redo_.clear();
  revision_ = 0;
  savedRevision_ = 0;
}

std::string_view ChartDocument::nextUndoLabel() const {
  return undo_.empty() ? std::string_view{} : undo_.back().label;
}

std::string_view ChartDocument::nextRedoLabel() const {
  return redo_.empty() ? std::string_view{} : redo_.back().label;
}

ApplyResult ChartDocument::apply(const EditOp &op, std::string label) {
  return apply(std::span<const EditOp>(&op, 1), std::move(label));
}

ApplyResult ChartDocument::apply(std::span<const EditOp> ops,
                                 std::string label) {
  ApplyResult result;
  if (ops.empty()) {
    result.ok = true;
    result.revision = revision_;
    return result;
  }

  Chart candidate = chart_;
  for (std::size_t i = 0; i < ops.size(); ++i) {
    std::string opError;
    if (!applySingleOp(candidate, ops[i], result.created, result.affected,
                       opError)) {
      result.ok = false;
      result.error = std::format("op[{}]: {}", i, opError);
      result.created.clear();
      result.affected.clear();
      result.revision = revision_;
      return result;
    }
  }

  if (undo_.size() >= maxHistory) {
    undo_.erase(undo_.begin());
  }
  undo_.push_back({std::move(chart_),
                   label.empty() ? std::format("Edit ({} ops)", ops.size())
                                 : std::move(label)});
  redo_.clear();
  chart_ = std::move(candidate);
  ++revision_;
  result.ok = true;
  result.revision = revision_;
  return result;
}

bool ChartDocument::undo() {
  if (undo_.empty()) {
    return false;
  }
  auto entry = std::move(undo_.back());
  undo_.pop_back();
  redo_.push_back({std::move(chart_), std::move(entry.label)});
  chart_ = std::move(entry.snapshot);
  ++revision_;
  return true;
}

bool ChartDocument::redo() {
  if (redo_.empty()) {
    return false;
  }
  auto entry = std::move(redo_.back());
  redo_.pop_back();
  undo_.push_back({std::move(chart_), std::move(entry.label)});
  chart_ = std::move(entry.snapshot);
  ++revision_;
  return true;
}

std::vector<LocatedNote> ChartDocument::query(const QueryFilter &filter) const {
  std::vector<LocatedNote> out;
  for (const auto side : noteSides) {
    if (filter.lane && *filter.lane != side) {
      continue;
    }
    for (const auto &note : notesFor(chart_, side)) {
      if (filter.fromBar && note.time < *filter.fromBar) {
        continue;
      }
      if (filter.toBar && note.time > *filter.toBar) {
        continue;
      }
      if (filter.type && note.type != *filter.type) {
        continue;
      }
      const double sec =
          chart_.barPerMin > 0.f ? audioSeconds(note.time, chart_) : 0.0;
      out.push_back({side, note, sec});
    }
  }
  std::ranges::stable_sort(out, [](const LocatedNote &a, const LocatedNote &b) {
    if (a.note.time != b.note.time) {
      return a.note.time < b.note.time;
    }
    if (a.lane != b.lane) {
      return static_cast<int>(a.lane) < static_cast<int>(b.lane);
    }
    if (a.note.position != b.note.position) {
      return a.note.position < b.note.position;
    }
    return std::to_underlying(a.note.id) < std::to_underlying(b.note.id);
  });
  return out;
}

std::optional<LocatedNote> ChartDocument::find(NoteKey key) const {
  const auto notes = notesFor(chart_, key.lane);
  const auto it = std::ranges::find(notes, key.id, &Note::id);
  if (it == notes.end()) {
    return std::nullopt;
  }
  const double sec =
      chart_.barPerMin > 0.f ? audioSeconds(it->time, chart_) : 0.0;
  return LocatedNote{key.lane, *it, sec};
}

std::optional<NoteKey> ChartDocument::resolveUniqueId(NoteId id) const {
  std::optional<NoteKey> found;
  for (const auto side : noteSides) {
    const auto notes = notesFor(chart_, side);
    if (std::ranges::find(notes, id, &Note::id) != notes.end()) {
      if (found) {
        return std::nullopt;
      }
      found = NoteKey{side, id};
    }
  }
  return found;
}

int ChartDocument::comboCount() const {
  int count = 0;
  for (const auto side : noteSides) {
    if (!chart_.laneEverActive(side)) {
      continue;
    }
    for (const auto &note : notesFor(chart_, side)) {
      if (isJudgedType(note.type) &&
          (side == NoteSide::Center ||
           chart_.regionAt(side, note.time) != RegionType::None)) {
        ++count;
      }
    }
  }
  return count;
}

std::vector<Note> &mutableNotesFor(Chart &chart, NoteSide side) {
  switch (side) {
  case NoteSide::Center:
    return chart.notes;
  case NoteSide::Left:
    return chart.notesLeft;
  case NoteSide::Right:
    return chart.notesRight;
  }
  std::unreachable();
}

std::string_view laneName(NoteSide side) {
  switch (side) {
  case NoteSide::Center:
    return "center";
  case NoteSide::Left:
    return "left";
  case NoteSide::Right:
    return "right";
  }
  std::unreachable();
}

std::optional<NoteSide> parseLaneName(std::string_view name) {
  if (name == "center") {
    return NoteSide::Center;
  }
  if (name == "left") {
    return NoteSide::Left;
  }
  if (name == "right") {
    return NoteSide::Right;
  }
  return std::nullopt;
}

std::string_view noteTypeName(NoteType type) {
  switch (type) {
  case NoteType::Tap:
    return "tap";
  case NoteType::Chain:
    return "chain";
  case NoteType::Hold:
    return "hold";
  case NoteType::Sub:
    return "sub";
  case NoteType::Bar:
    return "bar";
  }
  std::unreachable();
}

std::optional<NoteType> parseNoteTypeName(std::string_view name) {
  if (name == "tap") {
    return NoteType::Tap;
  }
  if (name == "chain") {
    return NoteType::Chain;
  }
  if (name == "hold") {
    return NoteType::Hold;
  }
  if (name == "sub") {
    return NoteType::Sub;
  }
  if (name == "bar") {
    return NoteType::Bar;
  }
  return std::nullopt;
}

std::string_view regionTypeName(RegionType region) {
  switch (region) {
  case RegionType::None:
    return "none";
  case RegionType::Mixer:
    return "mixer";
  case RegionType::Pad:
    return "pad";
  case RegionType::Auto:
    return "auto";
  }
  std::unreachable();
}

std::optional<RegionType> parseRegionTypeName(std::string_view name) {
  if (name == "none") {
    return RegionType::None;
  }
  if (name == "mixer") {
    return RegionType::Mixer;
  }
  if (name == "pad") {
    return RegionType::Pad;
  }
  if (name == "auto") {
    return RegionType::Auto;
  }
  return std::nullopt;
}

} // namespace dnx::editor
