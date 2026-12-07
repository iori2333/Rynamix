// Audio playback via SDL3_mixer.
//
// The rest of the viewer is already on SDL3, so the mixer comes along with it
// rather than dragging in a second audio stack.
#pragma once

#include "dnx/resources.h"
#include <memory>

namespace dnx {

class HitSound;
class Audio {
public:
  Audio();
  ~Audio();

  void init();
  void shutdown();
  void unload();
  void setRate(double rate);
  void setVolume(float volume);
  void setBgmVolume(float volume);
  void setEffectsVolume(float volume);
  HitSound &hitSound();
  void playFailureSound();
  bool isFailureSoundPlaying() const;

  // Takes a filesystem path: song names contain non-ASCII characters and
  // SDL accepts the UTF-8 path directly.
  void load(const ResourceId &file);
  void prepareSong(const ResourceId &file);
  bool songReady() const;
  void loadSong(const ResourceId &file);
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
