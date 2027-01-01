#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <dnx/editor/document.h>
#include <dnx/editor/serializer.h>

namespace dnx::editor {
namespace {

nlohmann::json notesToJson(std::span<const Note> notes) {
  nlohmann::json arr = nlohmann::json::array();
  for (const auto &note : notes) {
    arr.push_back({{"m_id", std::to_underlying(note.id)},
                   {"m_type", static_cast<int>(note.type)},
                   {"m_time", note.time},
                   {"m_position", note.position},
                   {"m_width", note.width},
                   {"m_subId", std::to_underlying(note.subId)}});
  }
  return arr;
}

std::vector<Note> notesFromJson(const nlohmann::json &arr) {
  if (!arr.is_array()) {
    throw std::invalid_argument("Expected a note array");
  }
  std::vector<Note> out;
  out.reserve(arr.size());
  for (const auto &item : arr) {
    out.push_back({NoteId{item.at("m_id").get<int>()},
                   static_cast<NoteType>(item.at("m_type").get<int>()),
                   item.at("m_time").get<float>(),
                   item.at("m_position").get<float>(),
                   item.at("m_width").get<float>(),
                   NoteId{item.at("m_subId").get<int>()}});
  }
  return out;
}

std::uint32_t crc32(std::span<const std::uint8_t> data) {
  static constexpr auto table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int bit = 0; bit < 8; ++bit) {
        c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      }
      t[i] = c;
    }
    return t;
  }();

  std::uint32_t crc = 0xFFFFFFFFu;
  for (const std::uint8_t b : data) {
    crc = table[(crc ^ b) & 0xFFu] ^ (crc >> 8);
  }
  return crc ^ 0xFFFFFFFFu;
}

void pushU16(std::vector<std::uint8_t> &buf, std::uint16_t v) {
  buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
  buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}

void pushU32(std::vector<std::uint8_t> &buf, std::uint32_t v) {
  buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
  buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
  buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
  buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

std::vector<std::uint8_t> bytesOf(std::string_view text) {
  return {reinterpret_cast<const std::uint8_t *>(text.data()),
          reinterpret_cast<const std::uint8_t *>(text.data() + text.size())};
}

} // namespace

nlohmann::json chartToJson(const Chart &chart) {
  ChartDocument doc(chart);
  nlohmann::json data;
  data["song"] = chart.songName;
  data["songId"] = chart.songId;
  data["mapId"] = chart.mapId;
  data["difficulty"] = chart.difficulty;
  data["level"] = chart.level;
  data["combo"] = doc.comboCount();
  data["barPerMin"] = chart.barPerMin;
  data["timeOffset"] = chart.timeOffset;
  if (chart.leftRegion != RegionType::Auto) {
    data["leftRegion"] = static_cast<int>(chart.leftRegion);
  }
  if (chart.rightRegion != RegionType::Auto) {
    data["rightRegion"] = static_cast<int>(chart.rightRegion);
  }
  data["notes"] = notesToJson(chart.notes);
  data["notesLeft"] = notesToJson(chart.notesLeft);
  data["notesRight"] = notesToJson(chart.notesRight);
  return data;
}

std::string serializeChart(const Chart &chart) {
  return chartToJson(chart).dump(2) + "\n";
}

Chart chartFromJson(const nlohmann::json &data) {
  Chart chart;
  data.at("song").get_to(chart.songName);
  data.at("songId").get_to(chart.songId);
  data.at("mapId").get_to(chart.mapId);
  chart.difficulty = std::string(
      canonicalDifficulty(data.at("difficulty").get<std::string>()));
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
  chart.notes = notesFromJson(data.at("notes"));
  chart.notesLeft = notesFromJson(data.at("notesLeft"));
  chart.notesRight = notesFromJson(data.at("notesRight"));
  return chart;
}

Chart parseChartBytes(std::span<const std::uint8_t> bytes) {
  return chartFromJson(nlohmann::json::parse(bytes.begin(), bytes.end()));
}

std::vector<std::uint8_t> buildStoreZip(std::span<const ZipEntry> entries) {
  std::vector<const ZipEntry *> ordered;
  ordered.reserve(entries.size());
  for (const auto &entry : entries) {
    ordered.push_back(&entry);
  }
  std::ranges::sort(ordered, [](const ZipEntry *a, const ZipEntry *b) {
    return a->path < b->path;
  });

  std::vector<std::uint8_t> out;
  struct CentralRecord {
    const ZipEntry *entry;
    std::uint32_t crc;
    std::uint32_t localOffset;
  };
  std::vector<CentralRecord> records;
  records.reserve(ordered.size());

  // Fixed DOS time/date (1980-01-01 00:00:00) for deterministic archives.
  constexpr std::uint16_t dosTime = 0;
  constexpr std::uint16_t dosDate = (1u << 5) | 1u;

  for (const ZipEntry *entry : ordered) {
    const auto offset = static_cast<std::uint32_t>(out.size());
    const auto sum = crc32(entry->data);
    const auto size = static_cast<std::uint32_t>(entry->data.size());
    const auto nameLen = static_cast<std::uint16_t>(entry->path.size());

    pushU32(out, 0x04034B50u); // Local file header signature
    pushU16(out, 20);          // Version needed (2.0)
    pushU16(out, 0x0800u);     // UTF-8 filename flag
    pushU16(out, 0);           // Compression: STORE
    pushU16(out, dosTime);
    pushU16(out, dosDate);
    pushU32(out, sum);
    pushU32(out, size);
    pushU32(out, size);
    pushU16(out, nameLen);
    pushU16(out, 0); // Extra length
    out.insert(out.end(), entry->path.begin(), entry->path.end());
    out.insert(out.end(), entry->data.begin(), entry->data.end());

    records.push_back({entry, sum, offset});
  }

  const auto cdOffset = static_cast<std::uint32_t>(out.size());
  for (const auto &rec : records) {
    const auto size = static_cast<std::uint32_t>(rec.entry->data.size());
    const auto nameLen = static_cast<std::uint16_t>(rec.entry->path.size());

    pushU32(out, 0x02014B50u);     // Central directory header signature
    pushU16(out, (3u << 8) | 20u); // Version made by: Unix, 2.0
    pushU16(out, 20);              // Version needed
    pushU16(out, 0x0800u);         // UTF-8 flag
    pushU16(out, 0);               // STORE
    pushU16(out, dosTime);
    pushU16(out, dosDate);
    pushU32(out, rec.crc);
    pushU32(out, size);
    pushU32(out, size);
    pushU16(out, nameLen);
    pushU16(out, 0);              // Extra
    pushU16(out, 0);              // Comment
    pushU16(out, 0);              // Disk start
    pushU16(out, 0);              // Internal attrs
    pushU32(out, 0100644u << 16); // External attrs (rw-r--r--)
    pushU32(out, rec.localOffset);
    out.insert(out.end(), rec.entry->path.begin(), rec.entry->path.end());
  }

  const auto cdSize = static_cast<std::uint32_t>(out.size() - cdOffset);
  const auto count = static_cast<std::uint16_t>(records.size());
  pushU32(out, 0x06054B50u); // End of central directory signature
  pushU16(out, 0);
  pushU16(out, 0);
  pushU16(out, count);
  pushU16(out, count);
  pushU32(out, cdSize);
  pushU32(out, cdOffset);
  pushU16(out, 0);

  return out;
}

std::vector<std::uint8_t> buildStandaloneSongZip(const SongExportSpec &spec) {
  if (spec.id.empty() || spec.name.empty() || spec.author.empty() ||
      spec.genre.empty() || spec.version < 1) {
    throw std::invalid_argument(
        "Song export requires non-empty id, name, author, genre, and positive "
        "integer version");
  }
  if (spec.charts.empty()) {
    throw std::invalid_argument("Song export requires at least one chart");
  }
  if (spec.audioBytes.empty() || spec.audioName.empty()) {
    throw std::invalid_argument("Song export requires non-empty audio");
  }
  if (!(spec.bpm > 0.f) || !(spec.durationSeconds > 0.0)) {
    throw std::invalid_argument(
        "Song export requires positive bpm and durationSeconds");
  }

  nlohmann::json chartRefs = nlohmann::json::array();
  std::vector<ZipEntry> entries;
  entries.push_back({spec.audioName, spec.audioBytes});
  if (!spec.coverName.empty() && !spec.coverBytes.empty()) {
    entries.push_back({spec.coverName, spec.coverBytes});
  }

  for (const auto &entry : spec.charts) {
    chartRefs.push_back({{"id", entry.id},
                         {"file", entry.file},
                         {"difficulty", entry.chart.difficulty},
                         {"level", entry.chart.level}});
    entries.push_back({entry.file, bytesOf(serializeChart(entry.chart))});
  }

  nlohmann::json songJson;
  songJson["formatVersion"] = 1;
  songJson["id"] = spec.id;
  songJson["name"] = spec.name;
  songJson["author"] = spec.author;
  songJson["version"] = spec.version;
  songJson["genre"] = spec.genre;
  songJson["cover"] = (!spec.coverName.empty() && !spec.coverBytes.empty())
                          ? spec.coverName
                          : "";
  songJson["audio"] = spec.audioName;
  songJson["preview"] = spec.audioName;
  songJson["bpm"] = spec.bpm;
  songJson["duration"] = spec.durationSeconds;
  songJson["charts"] = std::move(chartRefs);

  entries.push_back({"song.json", bytesOf(songJson.dump(2) + "\n")});
  return buildStoreZip(entries);
}

std::vector<std::uint8_t> encodeWav16(std::span<const float> interleaved,
                                      int sampleRate, int channels) {
  if (sampleRate <= 0 || channels <= 0 ||
      interleaved.size() % static_cast<std::size_t>(channels) != 0) {
    throw std::invalid_argument("Invalid PCM buffer for WAV encoding");
  }
  const auto dataBytes = static_cast<std::uint32_t>(interleaved.size() * 2);
  std::vector<std::uint8_t> out;
  out.reserve(44 + dataBytes);

  const auto pushTag = [&](std::string_view tag) {
    out.insert(out.end(), tag.begin(), tag.end());
  };
  pushTag("RIFF");
  pushU32(out, 36u + dataBytes);
  pushTag("WAVE");
  pushTag("fmt ");
  pushU32(out, 16u);
  pushU16(out, 1u); // PCM
  pushU16(out, static_cast<std::uint16_t>(channels));
  pushU32(out, static_cast<std::uint32_t>(sampleRate));
  pushU32(out, static_cast<std::uint32_t>(sampleRate * channels * 2));
  pushU16(out, static_cast<std::uint16_t>(channels * 2));
  pushU16(out, 16u);
  pushTag("data");
  pushU32(out, dataBytes);

  for (const float sample : interleaved) {
    const float clamped = std::clamp(sample, -1.f, 1.f);
    const auto q = static_cast<std::int16_t>(std::lrintf(clamped * 32767.f));
    pushU16(out, static_cast<std::uint16_t>(q));
  }
  return out;
}

std::vector<std::uint8_t> encodePngRgba(std::span<const std::uint8_t> rgba,
                                        int width, int height) {
  if (width <= 0 || height <= 0 ||
      rgba.size() != static_cast<std::size_t>(width) *
                         static_cast<std::size_t>(height) * 4u) {
    throw std::invalid_argument("Invalid RGBA buffer for PNG encoding");
  }

  const auto pushBe32 = [](std::vector<std::uint8_t> &buf, std::uint32_t v) {
    buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>(v & 0xFFu));
  };

  const auto pushChunk = [&](std::vector<std::uint8_t> &buf,
                             std::string_view type,
                             std::span<const std::uint8_t> payload) {
    pushBe32(buf, static_cast<std::uint32_t>(payload.size()));
    const std::size_t typeStart = buf.size();
    buf.insert(buf.end(), type.begin(), type.end());
    buf.insert(buf.end(), payload.begin(), payload.end());
    const std::uint32_t sum = crc32(std::span<const std::uint8_t>(
        buf.data() + typeStart, buf.size() - typeStart));
    pushBe32(buf, sum);
  };

  // Build raw filtered scanlines (filter byte 0 = None per row).
  const std::size_t rowBytes = static_cast<std::size_t>(width) * 4u;
  std::vector<std::uint8_t> raw;
  raw.reserve((rowBytes + 1u) * static_cast<std::size_t>(height));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);
    const std::size_t offset = static_cast<std::size_t>(y) * rowBytes;
    raw.insert(raw.end(), rgba.begin() + static_cast<std::ptrdiff_t>(offset),
               rgba.begin() + static_cast<std::ptrdiff_t>(offset + rowBytes));
  }

  // Wrap raw bytes in an RFC 1950 zlib stream using uncompressed DEFLATE
  // blocks.
  std::vector<std::uint8_t> zlib;
  zlib.reserve(raw.size() + (raw.size() / 65535u + 1u) * 5u + 6u);
  zlib.push_back(0x78); // CMF: DEFLATE, 32K window
  zlib.push_back(0x01); // FLG: FCHECK valid for 0x7801

  std::uint32_t s1 = 1;
  std::uint32_t s2 = 0;
  constexpr std::size_t maxBlock = 65535u;
  for (std::size_t pos = 0; pos < raw.size();) {
    const std::size_t len = std::min(maxBlock, raw.size() - pos);
    const bool finalBlock = (pos + len == raw.size());
    zlib.push_back(finalBlock ? 0x01u : 0x00u);
    const auto ulen = static_cast<std::uint16_t>(len);
    const auto nlen = static_cast<std::uint16_t>(~ulen);
    pushU16(zlib, ulen);
    pushU16(zlib, nlen);
    for (std::size_t i = 0; i < len; ++i) {
      const std::uint8_t b = raw[pos + i];
      zlib.push_back(b);
      s1 = (s1 + b) % 65521u;
      s2 = (s2 + s1) % 65521u;
    }
    pos += len;
  }
  pushBe32(zlib, (s2 << 16) | s1);

  std::vector<std::uint8_t> out;
  out.reserve(zlib.size() + 64u);
  constexpr std::array<std::uint8_t, 8> sig{137, 80, 78, 71, 13, 10, 26, 10};
  out.insert(out.end(), sig.begin(), sig.end());

  std::vector<std::uint8_t> ihdr;
  pushBe32(ihdr, static_cast<std::uint32_t>(width));
  pushBe32(ihdr, static_cast<std::uint32_t>(height));
  ihdr.push_back(8); // bit depth
  ihdr.push_back(6); // color type: RGBA
  ihdr.push_back(0); // compression
  ihdr.push_back(0); // filter
  ihdr.push_back(0); // interlace
  pushChunk(out, "IHDR", ihdr);
  pushChunk(out, "IDAT", zlib);
  pushChunk(out, "IEND", {});
  return out;
}

} // namespace dnx::editor
