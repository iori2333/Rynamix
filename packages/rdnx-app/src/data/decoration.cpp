#include "dnx/decoration.h"
#include "dnx/json.h"
#include "dnx/print.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace dnx {
namespace {
constexpr std::array keys{"characters", "backgrounds", "foregrounds", "titles"};

bool validId(std::string_view id) {
  return !id.empty() && std::ranges::all_of(id, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
           c == '_';
  });
}

ResourceId thumbnail(const ResourceId &root, const nlohmann::json &item) {
  for (const auto *key : {"preview", "image", "images"}) {
    if (const auto entry = item.find(key); entry != item.end()) {
      if (entry->is_array() && entry->empty()) {
        continue;
      }
      const auto &value = entry->is_array() ? entry->front() : *entry;
      auto image = decorationImage(root, value.get<std::string>());
      if (resources().exists(image)) {
        return image;
      }
    }
  }
  return {};
}

HealthModifiers characterHealth(const nlohmann::json &item) {
  const auto health = item.find("health");
  if (health == item.end()) {
    return {};
  }
  if (!health->is_object()) {
    throw std::invalid_argument("Character health must be an object");
  }
  const auto bonus = [&](const char *key) {
    const auto value = health->find(key);
    if (value == health->end()) {
      return 0;
    }
    const double percent = value->get<double>();
    if (!value->is_number_integer() ||
        percent < std::numeric_limits<int>::min() ||
        percent > std::numeric_limits<int>::max()) {
      throw std::invalid_argument("Character health bonuses must be integers");
    }
    return value->get<int>();
  };
  const int max = bonus("max");
  if (max <= -100) {
    throw std::invalid_argument("Character maximum health must be positive");
  }
  return {max, bonus("perfect"), bonus("good"), bonus("miss")};
}
} // namespace

ResourceId decorationImage(const ResourceId &root, std::string_view path) {
  if (path.find_first_of("\\:") != std::string_view::npos ||
      path.find('\0') != std::string_view::npos) {
    throw std::invalid_argument("Invalid decoration image path");
  }
  auto remaining = path;
  for (;;) {
    const auto slash = remaining.find('/');
    const auto segment = remaining.substr(0, slash);
    if (segment.empty() || segment == "." || segment == "..") {
      throw std::invalid_argument("Invalid decoration image path");
    }
    if (slash == std::string_view::npos) {
      break;
    }
    remaining.remove_prefix(slash + 1);
  }
  return root / path;
}

void to_json(nlohmann::json &data, const DecorationSelection &selection) {
  data = nlohmann::json::object();
  for (std::size_t i = 0; i < keys.size(); ++i) {
    data[keys[i]] = selection.paths[i];
  }
}

void from_json(const nlohmann::json &data, DecorationSelection &selection) {
  for (std::size_t i = 0; i < keys.size(); ++i) {
    if (const auto value = data.find(keys[i]);
        value != data.end() && value->is_string()) {
      value->get_to(selection.paths[i]);
    }
  }
}

const DecorationEntry *
selectedDecoration(const std::vector<DecorationEntry> &entries,
                   std::string_view path) {
  const auto it = std::ranges::find(entries, path, [](const auto &entry) {
    return std::string_view(entry.descriptor.path());
  });
  return it == entries.end() ? nullptr : &*it;
}

void readDecorationCatalog(DecorationCatalog &catalog, const ResourceId &root,
                           const nlohmann::json &manifest) {
  const auto declarations = manifest.find("decorations");
  if (declarations == manifest.end() || !declarations->is_object()) {
    return;
  }
  for (std::size_t i = 0; i < keys.size(); ++i) {
    const auto items = declarations->find(keys[i]);
    if (items == declarations->end() || !items->is_array()) {
      continue;
    }
    auto &entries = catalog[i];
    for (const auto &value : *items) {
      const auto *id = value.get_ptr<const std::string *>();
      if (!id || !validId(*id)) {
        continue;
      }
      const auto directory = root / "decorations" / keys[i] / *id;
      const auto descriptor = directory / "decoration.json";
      if (selectedDecoration(entries, descriptor.path())) {
        continue;
      }
      try {
        const auto item = readJson(descriptor);
        if (item.at("id") != *id) {
          throw std::invalid_argument(
              "Decoration ID does not match its manifest");
        }
        entries.push_back(
            {descriptor, thumbnail(directory, item), item.value("name", *id),
             i == slotIndex(DecorationSlot::Character) ? characterHealth(item)
                                                       : HealthModifiers{}});
      } catch (const std::exception &error) {
        dnx::println(stderr, "{}: {}", descriptor.uri(), error.what());
      }
    }
  }
}
} // namespace dnx
