#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <dnx/chart.h>
#include <dnx/json.h>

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
  if (text.empty() || text.contains('\0')) {
    throw std::invalid_argument("invalid tutorial text");
  }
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
  const auto readRegion = [&](const char *key) -> RegionType {
    const auto it = data.find(key);
    if (it == data.end() || it->is_null()) {
      return RegionType::Auto;
    }
    const int raw = it->get<int>();
    if (raw < 0 || raw > 3) {
      throw std::invalid_argument(std::string("Invalid ") + key);
    }
    return static_cast<RegionType>(raw);
  };
  chart.leftRegion = readRegion("leftRegion");
  chart.rightRegion = readRegion("rightRegion");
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

Chart loadChart(const ResourceId &file) {
  return parseChart(resources().read(file));
}

Chart parseChart(std::span<const std::uint8_t> bytes) {
  const auto data = nlohmann::json::parse(bytes.begin(), bytes.end());
  return readChart(data, data.at("song").get<std::string>());
}

TutorialHints::TutorialHints(const nlohmann::json &hints, Language language) {
  if (!hints.is_array() || hints.empty()) {
    throw std::invalid_argument("expected a nonempty tutorial hint list");
  }
  for (const auto &item : hints) {
    const auto &time = item.at("bar");
    if (!time.is_number()) {
      throw std::invalid_argument("expected a numeric tutorial bar");
    }
    const double bar = time.get<double>();
    if (!std::isfinite(bar) ||
        (hints_.empty() ? bar != 0 : bar <= hints_.back().bar)) {
      throw std::invalid_argument("tutorial hint bars must increase from zero");
    }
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
