// ReFlappy - asset and audio helpers.
#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace reflappy {

// Sets the window icon from a PNG file (used for the taskbar/dock icon).
bool setWindowIcon(SDL_Window* window, const std::string& path);

struct Sprite {
    std::string name;
    int w = 0;
    int h = 0;
    float u = 0.0f;
    float v = 0.0f;
    float uw = 0.0f;
    float vh = 0.0f;
};

// Loads assets/gfx/atlas.png + assets/atlas.txt (the same files the APK uses)
// and draws sub-rectangles of the atlas in the 288x512 logical coordinate space.
class Atlas {
public:
    bool load(SDL_Renderer* renderer, const std::string& assetDir);
    void shutdown();

    const Sprite& get(const std::string& name) const;
    bool has(const std::string& name) const;

    void draw(const std::string& name, float x, float y, float alpha = 1.0f,
              float angle = 0.0f, float scaleX = 1.0f, float scaleY = 1.0f) const;

    // Extra full-image assets that are not part of the atlas (splash/icon).
    bool loadImage(const std::string& name, const std::string& path);
    void drawImage(const std::string& name, float x, float y, float w, float h,
                   float alpha = 1.0f) const;

private:
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* atlasTexture_ = nullptr;
    int atlasWidth_ = 0;
    int atlasHeight_ = 0;
    std::unordered_map<std::string, Sprite> sprites_;
    std::unordered_map<std::string, SDL_Texture*> images_;
};

enum class Sfx {
    Point = 0,
    Die,
    Hit,
    Swoosh,
    Wing,
    Count
};

// A tiny software mixer on top of an SDL3 audio stream. The five original
// SoundPool effects are decoded from the APK's Ogg Vorbis files.
class Audio {
public:
    bool init(const std::string& assetDir);
    void shutdown();

    void play(Sfx sfx, float gain = 1.0f);
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }

private:
    struct Sound {
        std::vector<float> samples;  // stereo interleaved, 44100 Hz
        int frames = 0;
    };

    struct Voice {
        const Sound* sound = nullptr;
        int position = 0;
        float gain = 0.0f;
        bool active = false;
    };

    static void SDLCALL mixCallback(void* userdata, SDL_AudioStream* stream,
                                    int additionalAmount, int totalAmount);

    Sound loadOgg(const std::string& path);
    void mix(float* out, int frames);

    SDL_AudioStream* stream_ = nullptr;
    Sound sounds_[static_cast<int>(Sfx::Count)];
    Voice voices_[16];
    std::vector<float> scratch_;
    std::atomic<bool> enabled_{true};  // written by the main thread, read by the mixer
    std::atomic<bool> ready_{false};
    int sampleRate_ = 44100;
};

}  // namespace reflappy
