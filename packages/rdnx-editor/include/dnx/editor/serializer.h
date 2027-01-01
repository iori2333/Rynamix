#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <dnx/game/model.h>

namespace dnx::editor {

nlohmann::json chartToJson(const Chart &chart);
std::string serializeChart(const Chart &chart);
Chart chartFromJson(const nlohmann::json &data);
Chart parseChartBytes(std::span<const std::uint8_t> bytes);

struct SongExportChart {
  std::string id;
  std::string file; // e.g. "maps/normal.json"
  Chart chart;
};

struct SongExportSpec {
  std::string id;
  std::string name;
  std::string author;
  int version = 1;
  std::string genre = "Electronic";
  float bpm = 120.f;
  double durationSeconds = 0;
  std::string audioName = "audio.ogg";
  std::vector<std::uint8_t> audioBytes;
  std::string coverName;
  std::vector<std::uint8_t> coverBytes;
  std::vector<SongExportChart> charts;
};

struct ZipEntry {
  std::string path;
  std::vector<std::uint8_t> data;
};

// Writes a reproducible uncompressed ZIP archive (store method, fixed DOS
// timestamp) compatible with Rynamix's PhysFS/ZIP importer.
std::vector<std::uint8_t> buildStoreZip(std::span<const ZipEntry> entries);

// Packages song.json, charts, audio, and optional cover into a standalone
// importable Rynamix v1 song ZIP archive.
std::vector<std::uint8_t> buildStandaloneSongZip(const SongExportSpec &spec);

// Writes a standard 16-bit PCM stereo/mono WAV file from interleaved float
// samples in [-1, 1].
std::vector<std::uint8_t> encodeWav16(std::span<const float> interleaved,
                                      int sampleRate, int channels);

// Encodes tightly packed RGBA8 pixels into a standard PNG image.
std::vector<std::uint8_t> encodePngRgba(std::span<const std::uint8_t> rgba,
                                        int width, int height);

} // namespace dnx::editor
