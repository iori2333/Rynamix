#include "dnx/json.h"
#include "scenarios.h"
#include <format>
#include <imgui_internal.h>
#include <print>
#include <stdexcept>

void runLocalization(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  auto &settings = app.state().settings;
  expect(settings.language == Language::SimplifiedChinese,
         "existing and new settings default to Simplified Chinese");
  expect(parseLanguage("unknown") == defaultLanguage,
         "an unknown saved language uses the default");
  app.setFrameMode(FrameMode::Fps60, false);
  app.setStage(dnx::Stage::Settings);
  app.runFor(.1);

  constexpr std::array settingsTitles{"Settings", "设置", "設定", "設定"};
  constexpr std::array counts{"Songs: 42", "42 首", "42 首", "42 曲"};
  constexpr std::array buttonCenters{190.f, 480.f, 770.f, 1060.f};
  for (std::size_t i = 0; i < languages.size(); ++i) {
    const auto language = languages[i];
    click(app, buttonCenters[i], 206, i % 2 == 0);
    expect(settings.language == language &&
               ViewerSettings::load(settingsFile).language == language,
           "changing language applies immediately and persists it");
    const auto savedLanguage =
        readJson(settingsFile).at("language").get<std::string>();
    expect(savedLanguage == languageTag(language) &&
               parseLanguage(languageTag(language)) == language,
           "language settings round-trip through their tags");
    const auto tr = settings.texts();
    expect(std::string_view(tr(TextId::Settings)) == settingsTitles[i] &&
               tr.format(TextId::SongCount, 42) == counts[i],
           "the selected language supplies labels and formatted messages");
    expect(std::string_view(tr(TextId::ResultScore)) == "Score" &&
               std::string_view(tr(TextId::OptionBleed)) == "Bleed" &&
               difficultyDisplayName("BASIC", tr) == "Casual",
           "shared English terms keep their original spelling");
    for (std::size_t id = 0; id < static_cast<std::size_t>(TextId::Count);
         ++id) {
      const auto *cursor = tr(static_cast<TextId>(id));
      while (*cursor) {
        unsigned codepoint = 0;
        cursor += ImTextCharFromUtf8(&codepoint, cursor, nullptr);
        if (!ImGui::GetIO().FontDefault->IsGlyphInFont(codepoint)) {
          throw std::runtime_error(
              std::format("Missing glyph U+{:04X} for '{}'", codepoint,
                          tr(static_cast<TextId>(id))));
        }
      }
    }
  }
  click(app, 1100, 650);
  expect(ViewerSettings::load(settingsFile).language == Language::Japanese,
         "resetting application options preserves the chosen language");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("Language switching, persistence, formatting and glyphs passed");
}
