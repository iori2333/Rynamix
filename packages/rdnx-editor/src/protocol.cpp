#include <stdexcept>
#include <string>
#include <utility>

#include <dnx/editor/protocol.h>

namespace dnx::editor {
namespace {

NoteSide requireLane(const nlohmann::json &data, const char *key = "lane") {
  const auto str = data.at(key).get<std::string>();
  const auto parsed = parseLaneName(str);
  if (!parsed) {
    throw std::invalid_argument("Invalid lane: " + str);
  }
  return *parsed;
}

NoteType requireNoteType(const nlohmann::json &data, const char *key = "type") {
  const auto str = data.at(key).get<std::string>();
  const auto parsed = parseNoteTypeName(str);
  if (!parsed) {
    throw std::invalid_argument("Invalid note type: " + str);
  }
  return *parsed;
}

RegionType requireRegion(const nlohmann::json &val) {
  if (val.is_number_integer()) {
    const int n = val.get<int>();
    if (n >= 0 && n <= 3) {
      return static_cast<RegionType>(n);
    }
    throw std::invalid_argument("Region type must be 0, 1, 2, or 3");
  }
  const auto str = val.get<std::string>();
  const auto parsed = parseRegionTypeName(str);
  if (!parsed) {
    throw std::invalid_argument("Invalid region type: " + str);
  }
  return *parsed;
}

std::vector<NoteSide> optionalLanes(const nlohmann::json &data) {
  std::vector<NoteSide> out;
  if (!data.contains("lanes")) {
    return out;
  }
  for (const auto &item : data.at("lanes")) {
    const auto s = item.get<std::string>();
    const auto parsed = parseLaneName(s);
    if (!parsed) {
      throw std::invalid_argument("Invalid lane in lanes array: " + s);
    }
    out.push_back(*parsed);
  }
  return out;
}

} // namespace

nlohmann::json toJson(const NoteKey &key) {
  return {{"lane", laneName(key.lane)}, {"id", std::to_underlying(key.id)}};
}

nlohmann::json toJson(const LocatedNote &item) {
  nlohmann::json j{{"lane", laneName(item.lane)},
                   {"id", std::to_underlying(item.note.id)},
                   {"type", noteTypeName(item.note.type)},
                   {"time", item.note.time},
                   {"seconds", item.seconds},
                   {"position", item.note.position},
                   {"width", item.note.width}};
  if (item.note.subId != noNote) {
    j["subId"] = std::to_underlying(item.note.subId);
  }
  return j;
}

nlohmann::json toJson(const ValidationDiagnostic &diag) {
  nlohmann::json j{{"severity", diag.severity == DiagnosticSeverity::Error
                                    ? "error"
                                    : "warning"},
                   {"code", diag.code},
                   {"message", diag.message}};
  if (diag.bar) {
    j["bar"] = *diag.bar;
  }
  if (diag.lane) {
    j["lane"] = laneName(*diag.lane);
  }
  if (!diag.noteIds.empty()) {
    nlohmann::json ids = nlohmann::json::array();
    for (const auto id : diag.noteIds) {
      ids.push_back(std::to_underlying(id));
    }
    j["noteIds"] = std::move(ids);
  }
  return j;
}

nlohmann::json toJson(const InspectReport &report) {
  nlohmann::json density = nlohmann::json::array();
  for (const auto &entry : report.barDensity) {
    density.push_back(
        {{"bar", entry.bar}, {"notes", entry.noteCount}, {"nps", entry.nps}});
  }
  nlohmann::json diags = nlohmann::json::array();
  for (const auto &d : report.diagnostics) {
    diags.push_back(toJson(d));
  }
  nlohmann::json switches = nlohmann::json::array();
  for (const auto &sw : report.sideSwitches) {
    switches.push_back({{"side", laneName(sw.side)},
                        {"switchBar", sw.switchBar},
                        {"nextNoteBar", sw.nextNoteTime},
                        {"from", regionTypeName(sw.fromRegion)},
                        {"to", regionTypeName(sw.toRegion)}});
  }
  return {{"song", report.song},
          {"songId", report.songId},
          {"mapId", report.mapId},
          {"difficulty", report.difficulty},
          {"level", report.level},
          {"barPerMin", report.barPerMin},
          {"bpm", report.bpm},
          {"timeOffset", report.timeOffset},
          {"leftRegion", regionTypeName(report.leftRegion)},
          {"rightRegion", regionTypeName(report.rightRegion)},
          {"sideSwitches", std::move(switches)},
          {"totalNotes", report.totalNotes},
          {"combo", report.combo},
          {"lastNoteBar", report.lastNoteBar},
          {"durationSeconds", report.durationSeconds},
          {"laneCounts",
           {{"center", report.laneCounts[0]},
            {"left", report.laneCounts[1]},
            {"right", report.laneCounts[2]}}},
          {"typeCounts",
           {{"tap", report.typeCounts[0]},
            {"chain", report.typeCounts[1]},
            {"hold", report.typeCounts[2]},
            {"sub", report.typeCounts[3]},
            {"bar", report.typeCounts[4]}}},
          {"averageNps", report.averageNps},
          {"peakNps", report.peakNps},
          {"peakBar", report.peakBar},
          {"barDensity", std::move(density)},
          {"valid", !hasValidationErrors(report.diagnostics)},
          {"diagnostics", std::move(diags)}};
}

nlohmann::json toJson(const ApplyResult &result) {
  nlohmann::json created = nlohmann::json::array();
  for (const auto &k : result.created) {
    created.push_back(toJson(k));
  }
  nlohmann::json affected = nlohmann::json::array();
  for (const auto &k : result.affected) {
    affected.push_back(toJson(k));
  }
  nlohmann::json j{{"ok", result.ok},
                   {"revision", result.revision},
                   {"created", std::move(created)},
                   {"affected", std::move(affected)}};
  if (!result.error.empty()) {
    j["error"] = result.error;
  }
  return j;
}

QueryFilter parseQueryFilter(const nlohmann::json &data) {
  QueryFilter filter;
  if (data.contains("fromBar") && !data.at("fromBar").is_null()) {
    filter.fromBar = data.at("fromBar").get<double>();
  }
  if (data.contains("toBar") && !data.at("toBar").is_null()) {
    filter.toBar = data.at("toBar").get<double>();
  }
  if (data.contains("lane") && !data.at("lane").is_null()) {
    filter.lane = requireLane(data, "lane");
  }
  if (data.contains("type") && !data.at("type").is_null()) {
    filter.type = requireNoteType(data, "type");
  }
  return filter;
}

EditOp parseEditOp(const nlohmann::json &data) {
  const auto kind = data.at("op").get<std::string>();

  if (kind == "add_note") {
    AddNoteOp op;
    op.lane = data.contains("lane") ? requireLane(data) : NoteSide::Center;
    op.type = data.contains("type") ? requireNoteType(data) : NoteType::Tap;
    op.time = data.at("time").get<float>();
    op.position = data.value("position", 0.f);
    op.width = data.value("width", 1.f);
    return op;
  }

  if (kind == "add_hold") {
    AddHoldOp op;
    op.lane = data.contains("lane") ? requireLane(data) : NoteSide::Center;
    op.time = data.at("time").get<float>();
    op.endTime = data.at("endTime").get<float>();
    op.position = data.value("position", 0.f);
    op.width = data.value("width", 1.f);
    return op;
  }

  if (kind == "update_note") {
    UpdateNoteOp op;
    op.id = NoteId{data.at("id").get<int>()};
    if (data.contains("lane") && !data.at("lane").is_null()) {
      op.lane = requireLane(data, "lane");
    }
    if (data.contains("targetLane") && !data.at("targetLane").is_null()) {
      op.targetLane = requireLane(data, "targetLane");
    }
    if (data.contains("type") && !data.at("type").is_null()) {
      op.type = requireNoteType(data, "type");
    }
    if (data.contains("time") && !data.at("time").is_null()) {
      op.time = data.at("time").get<float>();
    }
    if (data.contains("position") && !data.at("position").is_null()) {
      op.position = data.at("position").get<float>();
    }
    if (data.contains("width") && !data.at("width").is_null()) {
      op.width = data.at("width").get<float>();
    }
    return op;
  }

  if (kind == "delete_notes") {
    DeleteNotesOp op;
    if (data.contains("notes")) {
      for (const auto &entry : data.at("notes")) {
        op.notes.push_back(
            {requireLane(entry, "lane"), NoteId{entry.at("id").get<int>()}});
      }
    }
    if (data.contains("ids")) {
      for (const auto &id : data.at("ids")) {
        op.ids.push_back(NoteId{id.get<int>()});
      }
    }
    return op;
  }

  if (kind == "shift_range") {
    ShiftRangeOp op;
    op.fromBar = data.at("fromBar").get<double>();
    op.toBar = data.at("toBar").get<double>();
    op.deltaBars = data.at("deltaBars").get<float>();
    op.lanes = optionalLanes(data);
    return op;
  }

  if (kind == "mirror_range") {
    MirrorRangeOp op;
    op.fromBar = data.at("fromBar").get<double>();
    op.toBar = data.at("toBar").get<double>();
    op.swapSides = data.value("swapSides", true);
    return op;
  }

  if (kind == "quantize_range") {
    QuantizeRangeOp op;
    op.fromBar = data.at("fromBar").get<double>();
    op.toBar = data.at("toBar").get<double>();
    op.gridDiv = data.value("gridDiv", 16);
    op.lanes = optionalLanes(data);
    return op;
  }

  if (kind == "set_metadata") {
    SetMetadataOp op;
    if (data.contains("song")) {
      op.song = data.at("song").get<std::string>();
    }
    if (data.contains("songId")) {
      op.songId = data.at("songId").get<std::string>();
    }
    if (data.contains("mapId")) {
      op.mapId = data.at("mapId").get<std::string>();
    }
    if (data.contains("difficulty")) {
      op.difficulty = data.at("difficulty").get<std::string>();
    }
    if (data.contains("level")) {
      op.level = data.at("level").get<int>();
    }
    if (data.contains("barPerMin")) {
      op.barPerMin = data.at("barPerMin").get<float>();
    } else if (data.contains("bpm")) {
      op.barPerMin = data.at("bpm").get<float>() / 4.f;
    }
    if (data.contains("timeOffset")) {
      op.timeOffset = data.at("timeOffset").get<float>();
    }
    if (data.contains("leftRegion")) {
      op.leftRegion = requireRegion(data.at("leftRegion"));
    }
    if (data.contains("rightRegion")) {
      op.rightRegion = requireRegion(data.at("rightRegion"));
    }
    return op;
  }

  throw std::invalid_argument("Unknown edit op: " + kind);
}

std::vector<EditOp> parseEditOps(const nlohmann::json &data) {
  const auto &list =
      data.is_object() && data.contains("ops") ? data.at("ops") : data;
  if (!list.is_array()) {
    throw std::invalid_argument("Expected an array of edit operations");
  }
  std::vector<EditOp> ops;
  ops.reserve(list.size());
  for (const auto &item : list) {
    ops.push_back(parseEditOp(item));
  }
  return ops;
}

} // namespace dnx::editor
