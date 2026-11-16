#pragma once
#include "dnx/note_geometry.h"
#include <filesystem>
#include <optional>
#include <vector>

namespace dnx {
struct SideCueFrame {
  float line = 1;
  bool black = false;
};
class SideCueAnimation {
public:
  void load(const std::filesystem::path &file);
  SideCueFrame frame(double age) const;

private:
  struct Key {
    double time;
    SideCueFrame value;
  };
  std::vector<Key> keys_;
};
class SideCue {
public:
  void reset(std::span<const Note> notes, double now, double lead);
  void update(std::span<const Note> notes, double now, double dt, double lead);
  SideCueFrame frame(const SideCueAnimation &animation) const;

private:
  std::size_t cursor_ = 0;
  double lastSpawn_ = -10;
  std::optional<double> age_;
};
} // namespace dnx
