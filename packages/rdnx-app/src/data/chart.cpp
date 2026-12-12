#include "dnx/chart.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "dnx/json.h"
#include "dnx/music_package.h"

namespace dnx {

std::string difficultyDisplayName(std::string_view name, Texts tr) {
  constexpr std::array labels{
      std::pair{"BASIC", TextId::DifficultyCasual},
      std::pair{"NORMAL", TextId::DifficultyNormal},
      std::pair{"HARD", TextId::DifficultyHard},
      std::pair{"MEGA", TextId::DifficultyMega},
      std::pair{"GIGA", TextId::DifficultyGiga},
      std::pair{"TERA", TextId::DifficultyTera},
      std::pair{"WAVE_TEST", TextId::DifficultyWaveTest}};
  for (const auto &[difficulty, label] : labels) {
    if (canonicalDifficulty(name) == difficulty) {
      return tr(label);
    }
  }
  std::string label(name);
  bool first = true;
  for (auto &letter : label) {
    if (letter == '_') {
      letter = ' ';
      first = true;
    } else {
      const auto value = static_cast<unsigned char>(letter);
      letter =
          static_cast<char>(first ? std::toupper(value) : std::tolower(value));
      first = false;
    }
  }
  return label;
}

namespace {
std::vector<Note> readNotes(const nlohmann::json &data) {
  if (!data.is_array()) {
    throw std::invalid_argument("Expected a chart note array");
  }
  std::vector<Note> notes;
  notes.reserve(data.size());
  for (const auto &item : data) {
    notes.push_back(
        {item.at("m_id").get<NoteId>(), item.at("m_type").get<NoteType>(),
         item.at("m_time").get<float>(), item.at("m_position").get<float>(),
         item.at("m_width").get<float>(), item.at("m_subId").get<NoteId>()});
  }
  return notes;
}

std::string tutorialText(const nlohmann::json &translations,
                         Language language) {
  auto text = translations.at(languageTag(language)).get<std::string>();
  if (text.empty() || text.contains('\0'))
    throw std::invalid_argument("invalid tutorial text");
  return text;
}

Chart readChart(const nlohmann::json &data, std::string name) {
  Chart chart;
  chart.songName = std::move(name);
  data.at("songId").get_to(chart.songId);
  data.at("mapId").get_to(chart.mapId);
  chart.difficulty =
      canonicalDifficulty(data.at("difficulty").get_ref<const std::string &>());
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
} // namespace

std::string Library::songKey(const SongEntry &song) const {
  return song.packageIndex ? packages.at(*song.packageIndex).id + "/" + song.id
                           : song.id;
}

ResourceId Library::resolve(const SongEntry &song,
                            const std::string &relative) const {
  return song.resourceRoot / relative;
}

ResourceId Library::resolveBga(const SongEntry &song,
                               const std::string &relative) const {
  constexpr std::string_view packagePrefix = "package:";
  if (song.packageIndex && relative.starts_with("package:bga/")) {
    return packages.at(*song.packageIndex).songsRoot.parent() /
           std::string_view(relative).substr(packagePrefix.size());
  }
  return resolve(song, relative);
}

Library loadLibrary(const ResourceId &indexFile) {
  const auto index = readJson(indexFile);
  if (index.at("version").get<int>() != 3) {
    throw std::invalid_argument("Unsupported library format");
  }
  Library library{indexFile.parent(), {}, {}};
  for (const auto &manifest :
       index.at("packages").get_ref<const nlohmann::json::array_t &>()) {
    loadMusicPackage(library, ResourceId::fromUri(manifest.get<std::string>()),
                     true);
  }
  std::ranges::sort(library.songs, {}, &SongEntry::name);
  return library;
}

Chart loadChart(const ResourceId &file) {
  return parseChart(resources().read(file));
}

Chart parseChart(std::span<const std::uint8_t> bytes) {
  const auto data = nlohmann::json::parse(bytes.begin(), bytes.end());
  return readChart(data, data.at("song").get<std::string>());
}

TutorialHints::TutorialHints(const nlohmann::json &hints, Language language) {
  if (!hints.is_array() || hints.empty())
    throw std::invalid_argument("expected a nonempty tutorial hint list");
  for (const auto &item : hints) {
    const auto &time = item.at("bar");
    if (!time.is_number())
      throw std::invalid_argument("expected a numeric tutorial bar");
    const double bar = time.get<double>();
    if (!std::isfinite(bar) ||
        (hints_.empty() ? bar != 0 : bar <= hints_.back().bar))
      throw std::invalid_argument("tutorial hint bars must increase from zero");
    hints_.push_back({bar, tutorialText(item.at("text"), language)});
  }
}

const std::string &TutorialHints::at(double bars) const {
  const auto next = std::ranges::upper_bound(hints_, bars, {}, &Hint::bar);
  // The chart offset can put the playback clock before the first bar.
  return (next == hints_.begin() ? next : std::prev(next))->text;
}

Tutorial loadTutorial(const ResourceId &file, Language language) {
  const auto data = readJson(file);
  return {readChart(data, tutorialText(data.at("song"), language)),
          TutorialHints(data.at("hints"), language),
          relativeFile(file.parent(), data.at("audio").get<std::string>())};
}
} // namespace dnx
