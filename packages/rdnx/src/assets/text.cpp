#include <algorithm>

#include <dnx/text.h>

namespace dnx {
namespace {
constexpr std::array tags{"en", "zh-Hans", "zh-Hant", "ja"};
constexpr std::array names{
    TextId::LanguageEnglish, TextId::LanguageSimplifiedChinese,
    TextId::LanguageTraditionalChinese, TextId::LanguageJapanese};
using Entry = std::array<const char *, languages.size()>;

constexpr Entry entry(const char *english) {
  return {english, english, english, english};
}

constexpr Entry entry(const char *english, const char *simplified,
                      const char *traditional, const char *japanese) {
  return {english, simplified, traditional, japanese};
}

constexpr std::array catalog{
#define LOCALIZED(id, ...) entry(__VA_ARGS__),
#include <dnx/text_catalog.inc>
#undef LOCALIZED
};
static_assert(catalog.size() == static_cast<std::size_t>(TextId::Count));

static_assert(std::ranges::all_of(catalog, [](const Entry &entry) {
  return std::ranges::all_of(entry, [](const char *text) { return *text; });
}));

constexpr auto languageIndex(Language language) {
  return static_cast<std::size_t>(language);
}
} // namespace

std::string_view languageTag(Language language) {
  return tags[languageIndex(language)];
}

Language parseLanguage(std::string_view tag) {
  const auto it = std::ranges::find(tags, tag);
  return it == tags.end() ? defaultLanguage : languages[it - tags.begin()];
}

const char *languageName(Language language) {
  return Texts(language)(names[languageIndex(language)]);
}

const char *Texts::operator()(TextId id) const {
  return catalog[static_cast<std::size_t>(id)][languageIndex(language_)];
}
} // namespace dnx
