#include "assets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

extern "C" {
int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels,
                             int* sample_rate, short** output);
}

namespace reflappy {

namespace {

// SDL_IOFromFile works with both plain files and Android APK assets, so all
// read-only game data goes through it instead of stdio/fstream.
bool readAssetFile(const std::string& path, std::vector<unsigned char>& out) {
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
    if (!io) {
        SDL_Log("ReFlappy: cannot open %s: %s", path.c_str(), SDL_GetError());
        return false;
    }
    const Sint64 size = SDL_GetIOSize(io);
    if (size <= 0 || size > 64 * 1024 * 1024) {
        SDL_Log("ReFlappy: invalid size for %s", path.c_str());
        SDL_CloseIO(io);
        return false;
    }
    out.resize(static_cast<size_t>(size));
    const size_t got = SDL_ReadIO(io, out.data(), out.size());
    SDL_CloseIO(io);
    if (got != out.size()) {
        SDL_Log("ReFlappy: short read for %s", path.c_str());
        out.clear();
        return false;
    }
    return true;
}

}  // namespace

bool setWindowIcon(SDL_Window* window, const std::string& path) {
    std::vector<unsigned char> bytes;
    if (!readAssetFile(path, bytes)) {
        SDL_Log("ReFlappy: cannot load window icon %s", path.c_str());
        return false;
    }
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                                            &w, &h, &channels, 4);
    if (!pixels) {
        SDL_Log("ReFlappy: cannot load window icon %s", path.c_str());
        return false;
    }
    SDL_Surface* surface =
        SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4);
    if (!surface) {
        stbi_image_free(pixels);
        return false;
    }
    // SDL copies the pixels into its own ARGB surface, so both the temporary
    // surface and the stb_image buffer can be released immediately.
    const bool ok = SDL_SetWindowIcon(window, surface);
    SDL_DestroySurface(surface);
    stbi_image_free(pixels);
    return ok;
}

namespace {

SDL_Texture* textureFromFile(SDL_Renderer* renderer, const std::string& path) {
    std::vector<unsigned char> bytes;
    if (!readAssetFile(path, bytes)) {
        SDL_Log("ReFlappy: cannot load image %s", path.c_str());
        return nullptr;
    }
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                                            &w, &h, &channels, 4);
    if (!pixels) {
        SDL_Log("ReFlappy: cannot load image %s: %s", path.c_str(), stbi_failure_reason());
        return nullptr;
    }

    SDL_Surface* surface =
        SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4);
    if (!surface) {
        SDL_Log("ReFlappy: SDL_CreateSurfaceFrom failed: %s", SDL_GetError());
        stbi_image_free(pixels);
        return nullptr;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    stbi_image_free(pixels);
    if (!texture) {
        SDL_Log("ReFlappy: SDL_CreateTextureFromSurface failed: %s", SDL_GetError());
        return nullptr;
    }
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return texture;
}

void setAlpha(SDL_Texture* texture, float alpha) {
    if (!texture) {
        return;
    }
    const int a = static_cast<int>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
    SDL_SetTextureAlphaMod(texture, static_cast<Uint8>(a));
}

}  // namespace

bool Atlas::load(SDL_Renderer* renderer, const std::string& assetDir) {
    shutdown();
    renderer_ = renderer;

    const std::string pngPath = assetDir + "/gfx/atlas.png";
    atlasTexture_ = textureFromFile(renderer, pngPath);
    if (!atlasTexture_) {
        SDL_Log("ReFlappy: atlas texture missing (%s)", pngPath.c_str());
        return false;
    }
    float width = 0.0f, height = 0.0f;
    SDL_GetTextureSize(atlasTexture_, &width, &height);
    atlasWidth_ = static_cast<int>(width);
    atlasHeight_ = static_cast<int>(height);

    const std::string txtPath = assetDir + "/atlas.txt";
    std::vector<unsigned char> atlasText;
    if (!readAssetFile(txtPath, atlasText)) {
        SDL_Log("ReFlappy: atlas description missing (%s)", txtPath.c_str());
        return false;
    }
    std::istringstream in(std::string(atlasText.begin(), atlasText.end()));

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream stream(line);
        Sprite sprite;
        if (!(stream >> sprite.name >> sprite.w >> sprite.h >> sprite.u >> sprite.v >>
              sprite.uw >> sprite.vh)) {
            continue;
        }
        sprites_[sprite.name] = sprite;
    }

    if (sprites_.empty()) {
        SDL_Log("ReFlappy: atlas description was empty");
        return false;
    }
    SDL_Log("ReFlappy: loaded %zu sprites from %dx%d atlas", sprites_.size(),
            atlasWidth_, atlasHeight_);
    return true;
}

void Atlas::shutdown() {
    for (auto& [name, texture] : images_) {
        SDL_DestroyTexture(texture);
    }
    images_.clear();
    if (atlasTexture_) {
        SDL_DestroyTexture(atlasTexture_);
        atlasTexture_ = nullptr;
    }
    sprites_.clear();
    renderer_ = nullptr;
}

const Sprite& Atlas::get(const std::string& name) const {
    auto it = sprites_.find(name);
    if (it == sprites_.end()) {
        static const Sprite missing;
        SDL_Log("ReFlappy: unknown sprite '%s'", name.c_str());
        return missing;
    }
    return it->second;
}

bool Atlas::has(const std::string& name) const {
    return sprites_.find(name) != sprites_.end();
}

void Atlas::draw(const std::string& name, float x, float y, float alpha, float angle,
                 float scaleX, float scaleY) const {
    if (!atlasTexture_ || !renderer_) {
        return;
    }
    auto it = sprites_.find(name);
    if (it == sprites_.end()) {
        SDL_Log("ReFlappy: unknown sprite '%s'", name.c_str());
        return;
    }
    const Sprite& sprite = it->second;
    if (alpha <= 0.0f) {
        return;
    }

    SDL_FRect src{sprite.u * atlasWidth_, sprite.v * atlasHeight_,
                  sprite.uw * atlasWidth_, sprite.vh * atlasHeight_};
    SDL_FRect dst{x, y, sprite.w * scaleX, sprite.h * scaleY};

    setAlpha(atlasTexture_, alpha);
    if (std::fabs(angle) < 0.001f) {
        SDL_RenderTexture(renderer_, atlasTexture_, &src, &dst);
    } else {
        SDL_RenderTextureRotated(renderer_, atlasTexture_, &src, &dst, angle, nullptr,
                                 SDL_FLIP_NONE);
    }
}

bool Atlas::loadImage(const std::string& name, const std::string& path) {
    if (!renderer_) {
        return false;
    }
    SDL_Texture* texture = textureFromFile(renderer_, path);
    if (!texture) {
        return false;
    }
    auto it = images_.find(name);
    if (it != images_.end()) {
        SDL_DestroyTexture(it->second);
    }
    images_[name] = texture;
    return true;
}

void Atlas::drawImage(const std::string& name, float x, float y, float w, float h,
                      float alpha) const {
    auto it = images_.find(name);
    if (it == images_.end() || !renderer_) {
        return;
    }
    SDL_FRect dst{x, y, w, h};
    setAlpha(it->second, alpha);
    SDL_RenderTexture(renderer_, it->second, nullptr, &dst);
}

bool Audio::init(const std::string& assetDir) {
    shutdown();
    static const char* files[] = {"sfx_point.ogg", "sfx_die.ogg", "sfx_hit.ogg",
                                  "sfx_swooshing.ogg", "sfx_wing.ogg"};
    for (int i = 0; i < 5; ++i) {
        sounds_[i] = loadOgg(assetDir + "/sounds/" + files[i]);
        if (sounds_[i].frames == 0) {
            SDL_Log("ReFlappy: audio disabled: could not decode %s", files[i]);
            return false;
        }
    }

    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, sampleRate_};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                        &Audio::mixCallback, this);
    if (!stream_) {
        SDL_Log("ReFlappy: audio disabled: %s", SDL_GetError());
        return false;
    }
    scratch_.assign(8192 * 2, 0.0f);
    ready_ = true;
    SDL_ResumeAudioStreamDevice(stream_);
    SDL_Log("ReFlappy: audio ready (%d Hz stereo)", sampleRate_);
    return true;
}

void Audio::shutdown() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    ready_ = false;
    for (auto& voice : voices_) {
        voice = Voice{};
    }
    for (auto& sound : sounds_) {
        sound = Sound{};
    }
}

Audio::Sound Audio::loadOgg(const std::string& path) {
    Sound sound;
    std::vector<unsigned char> bytes;
    if (!readAssetFile(path, bytes)) {
        return sound;
    }
    int channels = 0;
    int rate = 0;
    short* decoded = nullptr;
    const int frames = stb_vorbis_decode_memory(bytes.data(), static_cast<int>(bytes.size()),
                                                &channels, &rate, &decoded);
    if (frames <= 0 || !decoded) {
        return sound;
    }
    if (channels < 1) {
        channels = 1;
    }

    // All APK sounds are 44.1 kHz. Resample defensively if that ever changes.
    const float ratio = static_cast<float>(sampleRate_) / static_cast<float>(rate);
    const int outFrames = static_cast<int>(std::ceil(frames * ratio));
    sound.frames = outFrames;
    sound.samples.resize(static_cast<size_t>(outFrames) * 2);

    for (int i = 0; i < outFrames; ++i) {
        const float sourcePos = static_cast<float>(i) / ratio;
        const int i0 = std::clamp(static_cast<int>(sourcePos), 0, frames - 1);
        const int i1 = std::min(i0 + 1, frames - 1);
        const float t = sourcePos - static_cast<float>(i0);

        auto sample = [&](int frame, int channel) -> float {
            const int c = std::min(channel, channels - 1);
            const short value = decoded[frame * channels + c];
            return static_cast<float>(value) / 32768.0f;
        };

        if (channels == 1) {
            const float mono = sample(i0, 0) * (1.0f - t) + sample(i1, 0) * t;
            sound.samples[static_cast<size_t>(i) * 2 + 0] = mono;
            sound.samples[static_cast<size_t>(i) * 2 + 1] = mono;
        } else {
            sound.samples[static_cast<size_t>(i) * 2 + 0] =
                sample(i0, 0) * (1.0f - t) + sample(i1, 0) * t;
            sound.samples[static_cast<size_t>(i) * 2 + 1] =
                sample(i0, 1) * (1.0f - t) + sample(i1, 1) * t;
        }
    }

    free(decoded);
    return sound;
}

void Audio::play(Sfx sfx, float gain) {
    const int index = static_cast<int>(sfx);
    if (!ready_ || !enabled_ || index < 0 || index >= static_cast<int>(Sfx::Count)) {
        return;
    }
    if (sounds_[index].frames <= 0) {
        return;
    }

    SDL_LockAudioStream(stream_);
    for (auto& voice : voices_) {
        if (!voice.active) {
            voice.sound = &sounds_[index];
            voice.position = 0;
            voice.gain = gain;
            voice.active = true;
            break;
        }
    }
    SDL_UnlockAudioStream(stream_);
}

void Audio::mix(float* out, int frames) {
    std::memset(out, 0, static_cast<size_t>(frames) * 2 * sizeof(float));
    if (!enabled_) {
        return;
    }

    for (auto& voice : voices_) {
        if (!voice.active || !voice.sound) {
            continue;
        }
        const Sound& sound = *voice.sound;
        for (int i = 0; i < frames && voice.position < sound.frames; ++i, ++voice.position) {
            out[i * 2 + 0] += sound.samples[static_cast<size_t>(voice.position) * 2 + 0] *
                              voice.gain;
            out[i * 2 + 1] += sound.samples[static_cast<size_t>(voice.position) * 2 + 1] *
                              voice.gain;
        }
        if (voice.position >= sound.frames) {
            voice.active = false;
        }
    }

    for (int i = 0; i < frames * 2; ++i) {
        out[i] = std::clamp(out[i], -1.0f, 1.0f);
    }
}

void SDLCALL Audio::mixCallback(void* userdata, SDL_AudioStream* stream,
                                int additionalAmount, int totalAmount) {
    (void)totalAmount;
    auto* audio = static_cast<Audio*>(userdata);
    if (!audio || !audio->ready_ || additionalAmount <= 0) {
        return;
    }

    const int frameBytes = static_cast<int>(sizeof(float) * 2);
    int frames = additionalAmount / frameBytes;
    if (frames <= 0) {
        return;
    }
    if (static_cast<size_t>(frames * 2) > audio->scratch_.size()) {
        audio->scratch_.assign(static_cast<size_t>(frames) * 2, 0.0f);
    }

    audio->mix(audio->scratch_.data(), frames);
    SDL_PutAudioStreamData(stream, audio->scratch_.data(), frames * frameBytes);
}

}  // namespace reflappy
