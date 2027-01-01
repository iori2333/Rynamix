#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>
#include <utility>

#include <dnx/json.h>
#include <dnx/music_package.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/print.h>

namespace dnx {
namespace {
template <typename T>
T mediaValue(const nlohmann::json &data, const char *field,
             std::size_t chartIndex) {
  const auto &value = data.at(field);
  if (!value.is_array()) {
    return value.get<T>();
  }
  const auto count = value.size();
  if (count != 1 && count != data.at("charts").size()) {
    throw std::invalid_argument(
        std::format("{}: {} must contain one value or match charts",
                    data.at("id").get<std::string>(), field));
  }
  return value.at(count == 1 ? 0 : chartIndex).get<T>();
}

std::optional<BgaReference> readBga(const nlohmann::json &value) {
  if (value.is_null()) {
    return std::nullopt;
  }
  if (!value.is_object() || !value.contains("file") ||
      !value.at("file").is_string() ||
      value.at("file").get_ref<const std::string &>().empty()) {
    throw std::invalid_argument("BGA requires a non-empty file");
  }
  BgaReference ref{value.at("file").get<std::string>(), {}};
  if (value.contains("loop")) {
    const auto &loop = value.at("loop");
    if (!loop.is_object() || !loop.contains("start") || !loop.contains("end") ||
        !loop.at("start").is_number() || !loop.at("end").is_number()) {
      throw std::invalid_argument("BGA loop requires numeric start and end");
    }
    const double start = loop.at("start"), end = loop.at("end");
    if (!(start >= 0 && start < end && std::isfinite(end))) {
      throw std::invalid_argument("Invalid BGA loop interval");
    }
    ref.loop = render::VideoLoop{start, end};
  }
  return ref;
}
} // namespace

SongEntry readSongEntry(const nlohmann::json &data,
                        std::optional<std::size_t> packageIndex) {
  const auto &format = data.at("formatVersion");
  if (!format.is_number_integer() || format != 1) {
    throw std::invalid_argument("Unsupported song format");
  }
  SongEntry song;
  data.at("id").get_to(song.id);
  data.at("name").get_to(song.name);
  data.at("author").get_to(song.author);
  data.at("genre").get_to(song.genre);
  const auto &version = data.at("version");
  if (!version.is_number_integer() || version.get<int>() < 1) {
    throw std::invalid_argument(song.id +
                                ": version must be a positive integer");
  }
  song.version = version.get<int>();
  song.packageIndex = packageIndex;
  song.hasBga = data.contains("bga");
  const auto &charts = data.at("charts");

  if (!charts.is_array() || charts.empty()) {
    throw std::invalid_argument(song.id +
                                ": expected a non-empty charts array");
  }

  for (const auto &entry : charts) {
    const auto index = song.charts.size();
    auto bga = song.hasBga
                   ? readBga(mediaValue<nlohmann::json>(data, "bga", index))
                   : std::nullopt;
    song.charts.push_back(
        {entry.at("file"),
         entry.at("id"),
         std::string(canonicalDifficulty(
             entry.at("difficulty").get_ref<const std::string &>())),
         entry.at("level"),
         {mediaValue<std::string>(data, "cover", index),
          mediaValue<std::string>(data, "audio", index),
          mediaValue<std::string>(data, "preview", index),
          mediaValue<float>(data, "bpm", index),
          mediaValue<double>(data, "duration", index), std::move(bga)}});
  }

  return song;
}

namespace {
// Package readers only append. Keep indices stable if a later song fails.
void loadSource(Library &library, std::string source,
                std::vector<PackageError> *errors, auto load) {
  const auto songs = library.songs.size();
  const auto packages = library.packages.size();
  const auto ranks = library.ranks.size();
  std::array<std::size_t, decorationSlots.size()> decorations;
  for (std::size_t i = 0; i < decorations.size(); ++i) {
    decorations[i] = library.decorations[i].size();
  }
  try {
    load();
  } catch (const std::exception &error) {
    library.songs.resize(songs);
    library.packages.resize(packages);
    library.ranks.resize(ranks);
    for (std::size_t i = 0; i < decorations.size(); ++i) {
      library.decorations[i].resize(decorations[i]);
    }
    if (!errors) {
      throw;
    }
    errors->push_back({std::move(source), error.what()});
  }
}

void loadMusicPackage(Library &library, const ResourceId &manifest,
                      bool builtIn) {
  const auto data = readJson(manifest);
  const auto &format = data.at("formatVersion");
  if (!format.is_number_integer() || format != 1) {
    throw std::invalid_argument("Unsupported music package format");
  }
  const auto id = data.at("id").get<std::string>();

  if (!builtIn && id != manifest.parent().path()) {
    throw std::invalid_argument(
        "Music package ID must match its directory or ZIP filename: " + id);
  }

  if (std::ranges::find(library.packages, id, &MusicPackage::id) !=
      library.packages.end()) {
    throw std::invalid_argument("Duplicate music package ID: " + id);
  }

  const auto &version = data.at("version");
  if (!version.is_number_integer() || version.get<int>() < 1) {
    throw std::invalid_argument(id + ": version must be a positive integer");
  }
  const auto packageIndex = library.packages.size();
  const auto songsRoot = manifest.parent() / "songs";
  library.packages.push_back({id, data.at("name"), data.at("author"),
                              version.get<int>(), songsRoot, builtIn});
  readDecorationCatalog(library.decorations, manifest.parent(), data);

  if (const auto ranks = data.find("ranks"); ranks != data.end()) {
    std::size_t rankOrder = 0;
    for (const auto &value : *ranks) {
      const std::size_t orderInPackage = rankOrder++;
      try {
        const auto rankId = value.get<std::string>();
        const auto root = manifest.parent() / "ranks" / rankId;
        const auto rank = readJson(root / "rank.json");

        if (rank.at("formatVersion") != 1 || rank.at("id") != rankId) {
          throw std::invalid_argument(
              "Unsupported rank version or mismatched ID");
        }

        const auto media = [&](std::string_view key) {
          const auto path = rank.at(key).get<std::string>();
          constexpr std::string_view shared = "package:";
          return path.starts_with(shared)
                     ? manifest.parent() /
                           std::string_view(path).substr(shared.size())
                     : root / path;
        };
        RankEntry entry{rankId,
                        rank.at("name"),
                        packageIndex,
                        orderInPackage,
                        rank.value("level", -1),
                        media("cover"),
                        media("preview"),
                        {},
                        {}};

        for (const auto &stage : rank.at("stages")) {
          entry.stages.push_back(
              {stage.at("packageId"), stage.at("songId"), stage.at("chartId")});
        }

        if (entry.stages.empty()) {
          throw std::invalid_argument("Rank has no stages");
        }

        for (const auto &reward :
             rank.value("rewards", nlohmann::json::array())) {
          std::optional<Grade> grade;
          const auto threshold = reward.value("grade", nlohmann::json{});
          if (!threshold.is_null()) {
            const auto value = threshold.get<std::string>();
            if (!value.empty()) {
              if (value.size() != 1 ||
                  !gradeAtLeast(static_cast<Grade>(value.front()), Grade::F)) {
                throw std::invalid_argument("Invalid rank reward grade");
              }
              grade = static_cast<Grade>(value.front());
            }
          }
          DecorationCatalog decorations;
          readDecorationCatalog(decorations, root, reward);
          entry.rewards.push_back({grade, std::move(decorations)});
        }

        library.ranks.push_back(std::move(entry));
      } catch (const std::exception &error) {
        dnx::println(stderr, "load rank in {}: {}", id, error.what());
      }
    }
  }

  std::size_t songOrder = 0;
  for (const auto &songId :
       data.at("songs").get_ref<const nlohmann::json::array_t &>()) {
    const auto root = songsRoot / songId.get<std::string>();
    try {
      const auto manifest = readJson(root / "song.json");
      auto song = readSongEntry(manifest, packageIndex);
      song.orderInPackage = songOrder++;
      song.resourceRoot = root;
      library.songs.push_back(std::move(song));
      readDecorationCatalog(library.decorations, root, manifest);
    } catch (const std::exception &error) {
      throw std::runtime_error(
          std::format("{}: {}", root.path(), error.what()));
    }
  }
}

void loadExternal(Library &library, const ResourceId &root) {
  if (resources().exists(root / "package.json")) {
    loadMusicPackage(library, root / "package.json", false);
  } else {
    const auto manifest = readJson(root / "song.json");
    auto song = readSongEntry(manifest);
    if (std::ranges::any_of(library.songs, [&](const auto &entry) {
          return !entry.packageIndex && entry.id == song.id;
        })) {
      throw std::invalid_argument("Duplicate standalone song ID: " + song.id);
    }
    song.resourceRoot = root;
    library.songs.push_back(std::move(song));
    readDecorationCatalog(library.decorations, root, manifest);
  }
}
} // namespace

Library loadLibrary(const ResourceId &indexFile,
                    std::vector<PackageError> *errors) {
  const auto index = readJson(indexFile);
  if (index.at("formatVersion").get<int>() != 1) {
    throw std::invalid_argument("Unsupported library format");
  }
  Library library{indexFile.parent(), {}, {}};
  for (const auto &manifest :
       index.at("packages").get_ref<const nlohmann::json::array_t &>()) {
    const auto name = manifest.get<std::string>();
    loadSource(library, name, errors, [&] {
      loadMusicPackage(library, ResourceId::fromUri(name), true);
    });
  }
  return library;
}

void loadMusicPackages(Library &library,
                       std::span<const std::filesystem::path> sources,
                       std::vector<PackageError> *errors) {
  for (const auto &source : sources) {
    loadSource(library, pathToUtf8(source.filename()), errors, [&] {
      const auto root = ResourceId(platform::packageId(source));
      resources().mount(source, root);
      try {
        loadExternal(library, root);
      } catch (...) {
        resources().unmount(source);
        throw;
      }
    });
  }
}
} // namespace dnx
