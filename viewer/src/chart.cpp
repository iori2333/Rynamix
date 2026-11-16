#include "dnx/chart.h"

#include "dnx/pathutil.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <print>

#include "dnx/json.h"

namespace dnx {

namespace fs = std::filesystem;

const char* levelNameStr(LevelName l) {
    switch (l) {
        case LevelName::Basic: return "Basic";
        case LevelName::Normal: return "Normal";
        case LevelName::Hard: return "Hard";
        case LevelName::Mega: return "Mega";
        case LevelName::Giga: return "Giga";
        case LevelName::Tera: return "Tera";
        case LevelName::WaveTest: return "Wave Test";
    }
    return "?";
}

std::string difficultyDisplayName(std::string_view name) {
    std::string label(name);
    bool first=true;
    for(auto& letter:label) {
        if(letter=='_') { letter=' ';first=true; }
        else {
            const auto value=static_cast<unsigned char>(letter);
            letter=static_cast<char>(first ? std::toupper(value) : std::tolower(value));
            first=false;
        }
    }
    return label;
}

namespace {
std::vector<Note> readNotes(const nlohmann::json& data) {
    std::vector<Note> notes;
    notes.reserve(data.size());
    for (const auto& item : data) {
        notes.push_back({item.at("m_id").get<int>(),
                         item.at("m_type").get<NoteType>(),
                         item.at("m_time").get<float>(),
                         item.at("m_position").get<float>(),
                         item.at("m_width").get<float>(),
                         item.at("m_subId").get<int>()});
    }
    return notes;
}
}

fs::path Library::resolve(const SongEntry& song, const std::string& relative) const {
    return root / pathFromUtf8(song.dir) / pathFromUtf8(relative);
}

Library loadLibrary(const fs::path& root, const fs::path& indexFile) {
    const auto index = readJson(indexFile.empty() ? root.parent_path() / "library.json" : indexFile);
    Library library{root, {}};
    for (const auto& item : index.at("songs")) {
        SongEntry song;
        item.at("dir").get_to(song.dir);
        item.at("name").get_to(song.name);
        item.at("author").get_to(song.author);
        item.at("genre").get_to(song.genre);
        item.at("bpm").get_to(song.bpm);
        item.at("cover").get_to(song.cover);
        item.at("audio").get_to(song.audio);
        item.at("preview").get_to(song.preview);
        item.at("duration").get_to(song.duration);
        item.at("defaultOrder").get_to(song.defaultOrder);
        for (const auto& entry : item.at("charts")) {
            song.charts.push_back({entry.at("file").get<std::string>(),
                                   entry.at("id").get<std::string>(),
                                   entry.at("difficulty").get<std::string>(),
                                   entry.at("level").get<int>()});
        }
        library.songs.push_back(std::move(song));
    }
    std::ranges::sort(library.songs, {}, &SongEntry::name);
    return library;
}

Chart loadChart(const fs::path& file) {
    const auto data = readJson(file);
    Chart chart;
    data.at("song").get_to(chart.songName);
    data.at("songId").get_to(chart.songId);
    data.at("mapId").get_to(chart.mapId);
    data.at("difficulty").get_to(chart.difficulty);
    data.at("level").get_to(chart.level);
    data.at("barPerMin").get_to(chart.barPerMin);
    data.at("timeOffset").get_to(chart.timeOffset);
    data.at("leftRegion").get_to(chart.leftRegion);
    data.at("rightRegion").get_to(chart.rightRegion);
    chart.bpm = chart.barPerMin * 4.f;
    chart.notes = readNotes(data.at("notes"));
    chart.notesLeft = readNotes(data.at("notesLeft"));
    chart.notesRight = readNotes(data.at("notesRight"));
    return chart;
}
} // namespace dnx
