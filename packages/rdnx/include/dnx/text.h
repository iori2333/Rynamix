#pragma once

#include <array>
#include <format>
#include <string>
#include <string_view>

namespace dnx {
enum class Language {
  English,
  SimplifiedChinese,
  TraditionalChinese,
  Japanese
};

inline constexpr std::array languages{
    Language::English, Language::SimplifiedChinese,
    Language::TraditionalChinese, Language::Japanese};
inline constexpr Language defaultLanguage = Language::SimplifiedChinese;

std::string_view languageTag(Language language);
Language parseLanguage(std::string_view tag);
const char *languageName(Language language);

enum class TextId {
#define LOCALIZED(id, ...) id,
#include <dnx/text_catalog.inc>
#undef LOCALIZED
  Count
};

class Texts {
public:
  constexpr explicit Texts(Language language) : language_(language) {}
  const char *operator()(TextId id) const;

  template <typename... Args>
  std::string format(TextId id, const Args &...args) const {
    return std::vformat((*this)(id), std::make_format_args(args...));
  }

private:
  Language language_;
};

std::string difficultyDisplayName(std::string_view name,
                                  Texts tr = Texts(defaultLanguage));
} // namespace dnx
