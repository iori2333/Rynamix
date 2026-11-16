#include "dnx/audio.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include <SDL3_mixer/SDL_mixer.h>

#include "dnx/pathutil.h"

namespace dnx {

namespace fs = std::filesystem;

struct Audio::Impl {
    MIX_Mixer*   mixer = nullptr;
    MIX_Track*   track = nullptr;
    MIX_Audio*   audio = nullptr;
    int          rate = 48000;   // mixer output rate, for frame <-> seconds
    double       dur = 0;

    ~Impl() {
        if (audio) MIX_DestroyAudio(audio);
        if (track) MIX_DestroyTrack(track);
        if (mixer) MIX_DestroyMixer(mixer);
        if (initialized) MIX_Quit();
    }

    bool initialized = false;
};

Audio::Audio() : impl_(std::make_unique<Impl>()) {
    if (!MIX_Init()) {
        std::println(stderr, "audio: MIX_Init failed ({}); playback disabled",
                     SDL_GetError());
        return;
    }
    impl_->initialized = true;
    // The default output device; SDL_Init(SDL_INIT_AUDIO) already ran in App.
    impl_->mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!impl_->mixer) {
        std::println(stderr, "audio: mixer init failed ({}); playback disabled",
                     SDL_GetError());
        return;
    }
    SDL_AudioSpec spec{};
    if (MIX_GetMixerFormat(impl_->mixer, &spec) && spec.freq > 0) {
        impl_->rate = spec.freq;
    }
    impl_->track = MIX_CreateTrack(impl_->mixer);
    if (!impl_->track) {
        std::println(stderr, "audio: cannot create track ({})", SDL_GetError());
    }
}

Audio::~Audio() = default;

bool Audio::load(const fs::path& file) {
    if (!impl_->mixer || !impl_->track) return false;

    if (impl_->audio) {
        MIX_SetTrackAudio(impl_->track, nullptr);
        MIX_DestroyAudio(impl_->audio);
        impl_->audio = nullptr;
    }
    impl_->dur = 0;

    // MIX_LoadAudio opens the path with the ANSI CRT, so names like
    // "Anökumene" fail there. std::ifstream's path overload is wide on
    // Windows; feed the bytes through an SDL_IOStream instead.
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        std::println(stderr, "audio: cannot open {}", pathToUtf8(file));
        return false;
    }
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>()};
    if (bytes.empty()) {
        std::println(stderr, "audio: empty file {}", pathToUtf8(file));
        return false;
    }

    SDL_IOStream* io = SDL_IOFromConstMem(bytes.data(), bytes.size());
    if (!io) {
        std::println(stderr, "audio: SDL_IOFromConstMem failed ({})", SDL_GetError());
        return false;
    }
    // SDL keeps a pointer into our buffer while decoding, so decode fully
    // before returning (predecode pass below) and free it afterwards.
    impl_->audio = MIX_LoadAudio_IO(impl_->mixer, io, true /*predecode*/, true /*closeio*/);
    io = nullptr;   // ownership moved into MIX

    if (!impl_->audio) {
        std::println(stderr, "audio: cannot decode {} ({})", pathToUtf8(file),
                     SDL_GetError());
        return false;
    }

    if (!MIX_SetTrackAudio(impl_->track, impl_->audio)) {
        std::println(stderr, "audio: cannot bind track ({})", SDL_GetError());
        return false;
    }
    impl_->dur = (double)MIX_GetAudioDuration(impl_->audio) / (double)impl_->rate;
    return true;
}

void Audio::play() {
    if (!impl_->track) return;
    const bool ok = MIX_PlayTrack(impl_->track, 0);
    if (!ok) {
        std::println(stderr, "audio: MIX_PlayTrack failed ({})", SDL_GetError());
    }
}
void Audio::pause() {
    if (impl_->track) MIX_PauseTrack(impl_->track);
}
void Audio::stop() {
    if (!impl_->track) return;
    MIX_StopTrack(impl_->track, 0);
    MIX_SetTrackPlaybackPosition(impl_->track, 0);
}
void Audio::seek(double seconds) {
    if (!impl_->track) return;
    if (seconds < 0) seconds = 0;
    if (impl_->dur > 0 && seconds > impl_->dur) seconds = impl_->dur;
    MIX_SetTrackPlaybackPosition(impl_->track, (Sint64)(seconds * (double)impl_->rate));
}

bool Audio::isLoaded() const { return impl_->audio != nullptr; }
bool Audio::isPlaying() const {
    return impl_->track && MIX_TrackPlaying(impl_->track);
}
double Audio::position() const {
    if (!impl_->track || impl_->rate <= 0) return 0;
    return (double)MIX_GetTrackPlaybackPosition(impl_->track) / (double)impl_->rate;
}
double Audio::duration() const { return impl_->dur; }

}  // namespace dnx
