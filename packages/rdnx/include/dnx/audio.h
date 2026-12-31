#pragma once

#include <memory>
#include <string_view>

#include <dnx/resources.h>

namespace dnx {

enum class Judgment;
enum class NoteType : int;
struct Theme;

class Audio {
public:
  Audio();
  ~Audio();

  void init();
  void loadEffects(const Theme &theme);
  void loadMusic(const Theme &theme, std::string_view key);
  void shutdown();
  void unload();
  void clearCache();
  void setRate(double rate);
  void setVolume(float volume);
  void setBgmVolume(float volume);
  void setEffectsVolume(float volume);
  void playHitSound(NoteType type, Judgment result);
  void playFailureSound();
  bool isFailureSoundPlaying() const;

  void load(const ResourceId &file);
  void playPreview(const ResourceId &file, double fadeInSeconds);
  void updatePreview();
  void prepareSong(const ResourceId &file);
  bool songReady() const;
  void loadSong(const ResourceId &file, double previewFadeOut = 0);
  void play(bool loop = false, double fadeInSeconds = 0);
  void fadeOut(double seconds);
  bool isFading() const;
  void pause();
  void stop();
  void seek(double seconds);

  bool isLoaded() const;
  bool isPlaying() const;
  bool isLooping() const;
  double position() const; // seconds into the track
  double duration() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace dnx
