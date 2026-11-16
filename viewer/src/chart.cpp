#include "dnx/chart.h"

#include "dnx/pathutil.h"

#include <algorithm>
#include <string_view>
#include <print>

#include "dnx/json.h"

namespace dnx {

namespace fs = std::filesystem;

const char* levelNameStr(LevelName l) {
    switch (l) {
        case LevelName::Basic: return "BASIC";
        case LevelName::Normal: return "NORMAL";
        case LevelName::Hard: return "HARD";
        case LevelName::Mega: return "MEGA";
        case LevelName::Giga: return "GIGA";
        case LevelName::Tera: return "TERA";
        case LevelName::WaveTest: return "WAVE_TEST";
    }
    return "?";
}

namespace {

RegionType parseRegion(int v) {
    switch (v) {
        case 1: return RegionType::Mixer;
        case 2: return RegionType::Piano;
        default: return RegionType::Pad;
    }
}

void readNotes(const json::Value* arr, std::vector<Note>& out) {
    if (!arr || !arr->isArr()) return;
    out.reserve(arr->arr.size());
    for (auto& p : arr->arr) {
        if (!p || !p->isObj()) continue;
        Note n;
        n.id       = p->get("m_id")      ? p->get("m_id")->asInt()      : 0;
        n.type     = (NoteType)(p->get("m_type") ? p->get("m_type")->asInt() : 0);
        n.time     = (float)(p->get("m_time") ? p->get("m_time")->asNum() : 0.0);
        n.position = (float)(p->get("m_position") ? p->get("m_position")->asNum() : 0.0);
        n.width    = (float)(p->get("m_width") ? p->get("m_width")->asNum() : 0.0);
        n.subId    = p->get("m_subId") ? p->get("m_subId")->asInt() : -1;
        out.push_back(n);
    }
}

}  // namespace

fs::path Library::resolve(const SongEntry& s, const std::string& rel) const {
    return root / s.dir / rel;
}

std::optional<Library> loadLibrary(const fs::path& root, const fs::path& indexFile) {
    fs::path idx = indexFile;
    if (idx.empty()) idx = root.parent_path() / "library.json";

    std::string err;
    auto doc = json::Value::parseFile(idx, &err);
    if (!doc || !doc->isObj()) {
        std::println(stderr,
                     "library index not found or unreadable: {}\n"
                     "  generate it with: python tools/extract/build_library.py",
                     pathToUtf8(idx));
        return std::nullopt;
    }

    Library lib;
    lib.root = root;

    const json::Value* songs = doc->get("songs");
    if (!songs || !songs->isArr()) {
        std::println(stderr, "library index has no 'songs' array: {}", pathToUtf8(idx));
        return std::nullopt;
    }

    lib.songs.reserve(songs->arr.size());
    for (auto& sp : songs->arr) {
        if (!sp || !sp->isObj()) continue;
        SongEntry s;
        if (auto* v = sp->get("dir"))    s.dir = v->asStr();
        if (auto* v = sp->get("name"))   s.name = v->asStr();
        if (auto* v = sp->get("author")) s.author = v->asStr();
        if (auto* v = sp->get("bpm"))    s.bpm = (float)v->asNum();
        if (auto* v = sp->get("cover"))  s.cover = v->asStr();
        if (auto* v = sp->get("audio"))  s.audio = v->asStr();

        if (auto* charts = sp->get("charts"); charts && charts->isArr()) {
            for (auto& cp : charts->arr) {
                if (!cp || !cp->isObj()) continue;
                ChartRef c;
                if (auto* v = cp->get("file"))       c.file = v->asStr();
                if (auto* v = cp->get("id"))         c.mapId = v->asStr();
                if (auto* v = cp->get("difficulty")) c.difficulty = v->asStr();
                if (auto* v = cp->get("level"))      c.level = v->asInt();
                if (!c.file.empty()) s.charts.push_back(std::move(c));
            }
        }
        if (s.dir.empty() || s.charts.empty()) continue;
        lib.songs.push_back(std::move(s));
    }

    std::sort(lib.songs.begin(), lib.songs.end(),
              [](const SongEntry& a, const SongEntry& b) { return a.name < b.name; });
    return lib;
}

std::optional<Chart> loadChart(const fs::path& jsonPath) {
    std::string err;
    auto root = json::Value::parseFile(jsonPath, &err);
    if (!root || !root->isObj()) {
        std::println(stderr, "chart: {}: {}", pathToUtf8(jsonPath),
                     err.empty() ? std::string_view{"parse failed"}
                                 : std::string_view{err});
        return std::nullopt;
    }

    Chart c;
    if (auto* v = root->get("song"))       c.songName = v->asStr();
    if (auto* v = root->get("songId"))     c.songId = v->asStr();
    if (auto* v = root->get("mapId"))      c.mapId = v->asStr();
    if (auto* v = root->get("difficulty")) c.difficulty = v->asStr();
    if (auto* v = root->get("level"))      c.level = v->asInt();
    if (auto* v = root->get("barPerMin"))  c.barPerMin = (float)v->asNum();
    if (auto* v = root->get("timeOffset")) c.timeOffset = (float)v->asNum();
    if (auto* v = root->get("leftRegion"))  c.leftRegion = parseRegion(v->asInt());
    if (auto* v = root->get("rightRegion")) c.rightRegion = parseRegion(v->asInt());

    c.bpm = c.barPerMin * 4.0f;  // m_barPerMin == BPM / 4

    readNotes(root->get("notes"), c.notes);
    readNotes(root->get("notesLeft"), c.notesLeft);
    readNotes(root->get("notesRight"), c.notesRight);

    if (c.barPerMin <= 0.f) {
        std::println(stderr, "chart: {}: barPerMin is zero", pathToUtf8(jsonPath));
        return std::nullopt;
    }
    return c;
}

}  // namespace dnx
