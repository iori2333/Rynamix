#pragma once
#include "dnx/app.h"
#include <filesystem>

void expect(bool condition, const char *message);
void click(dnx::App &app, float x, float y, bool touch = false,
           Uint8 button = SDL_BUTTON_LEFT);
void waitForGameplayPlayback(dnx::App &app);
void finger(dnx::App &app, SDL_EventType type, float x, float y, Uint64 timestamp);
void runPreferences(dnx::App &app, const std::filesystem::path &settingsFile);
void runDisplay(dnx::App &app, const std::filesystem::path &settingsFile);
void runNavigation(dnx::App &app, const std::filesystem::path &settingsFile);
void runDecorations(dnx::App &app, const std::filesystem::path &settingsFile);
void runSorting(dnx::App &app, const std::filesystem::path &settingsFile);
void runPause(dnx::App &app, const std::filesystem::path &settingsFile);

void runLifecycle(dnx::App &app, const std::filesystem::path &settingsFile);

void runMusicPackages(dnx::App &app, const std::filesystem::path &settingsFile);
void runStandaloneSongs(dnx::App &app,
                        const std::filesystem::path &settingsFile);

int sampleSong(dnx::App &app);

void runChartMedia(dnx::App &app, const std::filesystem::path &settingsFile);
void runSystemAudio(dnx::App &app, const std::filesystem::path &settingsFile);
void runBgaFilter(dnx::App &app, const std::filesystem::path &settingsFile);
void runTutorial(dnx::App &app, const std::filesystem::path &settingsFile);
void runLocalization(dnx::App &app, const std::filesystem::path &settingsFile);
