#pragma once
namespace dnx {
class App;
class SettingsStage {
public:
  void draw(App &app);

private:
  void drawDisplaySettings(App &app);
  void drawAudioAndChartSettings(App &app);
};
} // namespace dnx
