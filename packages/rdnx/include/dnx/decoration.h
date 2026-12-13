#pragma once

#include <array>

#include <nlohmann/json.hpp>

#include <dnx/game/model.h>
#include <dnx/resources.h>

namespace dnx {
enum class DecorationSlot { Character, Background, Foreground, Title };
inline constexpr std::array decorationSlots{
    DecorationSlot::Character, DecorationSlot::Background,
    DecorationSlot::Foreground, DecorationSlot::Title};
inline constexpr std::array decorationKeys{"characters", "backgrounds",
                                           "foregrounds", "titles"};

static_assert(decorationKeys.size() == decorationSlots.size());

constexpr std::size_t slotIndex(DecorationSlot slot) {
  return static_cast<std::size_t>(slot);
}

struct DecorationEntry {
  ResourceId descriptor;
  ResourceId thumbnail;
  std::string name;
  HealthModifiers health{};
};

using DecorationCatalog =
    std::array<std::vector<DecorationEntry>, decorationSlots.size()>;

struct DecorationSelection {
  std::array<std::string, decorationSlots.size()> paths{
      "packages/dynamix/decorations/characters/_avator_d/decoration.json"};
};

void to_json(nlohmann::json &data, const DecorationSelection &selection);
void from_json(const nlohmann::json &data, DecorationSelection &selection);
void readDecorationCatalog(DecorationCatalog &catalog, const ResourceId &root,
                           const nlohmann::json &manifest);
const DecorationEntry *
selectedDecoration(const std::vector<DecorationEntry> &entries,
                   std::string_view path);
ResourceId decorationImage(const ResourceId &root, std::string_view path);
} // namespace dnx
