// Audio playback via SDL3_mixer.
//
// The rest of the viewer is already on SDL3, so the mixer comes along with it
// rather than dragging in a second audio stack.
#pragma once

#include <filesystem>
#include <memory>

namespace dnx {

class Audio {
public:
    Audio();
    ~Audio();

    // Takes a filesystem path: song names contain non-ASCII characters and
    // MIX_LoadAudio only accepts a narrow (ANSI) path, so the bytes are read
    // through std::ifstream and handed over as an SDL_IOStream.
    bool load(const std::filesystem::path& file);
    void play();
    void pause();
    void stop();
    void seek(double seconds);

    bool   isLoaded() const;
    bool   isPlaying() const;
    double position() const;   // seconds into the track
    double duration() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace dnx
