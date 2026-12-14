// ReFlappy - gameplay, state machine and rendering.
#pragma once

#include <cstdint>
#include <string>

#include "assets.hpp"

namespace reflappy {

enum class Phase {
    Splash,
    Title,
    Playing,
    Dying,
    GameOver
};

class Game {
public:
    Game(Atlas& atlas, Audio& audio, std::string savePath);

    void update();
    void render();

    void pointerDown(float x, float y);
    void pointerUp(float x, float y);
    void keyFlap();   // Space / Up / Z
    void keyStart();  // Enter: acts like tapping "Play"

    void skipSplash();
    void resetToTitle();

    // Used by the deterministic demo / screenshot mode.
    void setAutopilot(bool enabled, int stopAtScore = -1);
    void setSeed(uint32_t seed);

    Phase phase() const { return phase_; }
    int score() const { return score_; }
    int best() const { return best_; }
    int birdY() const { return bird_.y; }
    bool birdIdle() const { return bird_.idle; }
    bool panelDone() const { return panelState_ == PanelState::Done; }
    int pipeX(int index) const { return pipeX_[index]; }
    int pipeGap(int index) const { return pipeGap_[index]; }
    int warmup() const { return warmup_; }
    uint64_t tick() const { return tick_; }

private:
    struct Rng {
        int32_t y = 0;
        int32_t z = 0;
        void seed(uint32_t value) {
            y = static_cast<int32_t>(value % 32000);
            z = static_cast<int32_t>(value % 65535);
        }
        int next() {
            z = static_cast<int32_t>(36969u * static_cast<uint32_t>(z & 0xffff) +
                                     static_cast<uint32_t>(z >> 16));
            y = static_cast<int32_t>(static_cast<uint32_t>(y & 0xffff) * 18000u +
                                     static_cast<uint32_t>(y >> 16));
            const uint32_t value = (static_cast<uint32_t>(z) << 16) +
                                   static_cast<uint32_t>(y);
            return static_cast<int>(value & 0x7fffffffu);
        }
        int range(int from, int to) {
            if (to <= from) {
                return from;
            }
            return from + next() % (to - from);
        }
    };

    struct Tween {
        float from = 0.0f;
        float to = 0.0f;
        float value = 0.0f;
        int frame = 0;
        int duration = 0;
        int easing = 11;
        bool active = false;

        void start(float a, float b, float seconds, int ease);
        void update();
        bool done() const { return !active; }
    };

    struct FrameAnim {
        int frames[12] = {0};
        int count = 0;
        int index = 0;
        float frameMs = 100.0f;
        float accumulator = 0.0f;
        bool loop = false;
        bool done = true;

        void start(const int* values, int numberOfFrames, float fps, bool looping);
        void update();
        int current() const { return frames[index]; }
    };

    struct Bird {
        int x = 80;
        int y = 246;
        float velocity = 0.0f;
        float acceleration = 1.0f;
        float rotation = 0.0f;
        float rotationVelocity = 0.0f;
        float rotationAcceleration = 0.4f;
        int bobAngle = 0;
        float bobOffset = 0.0f;
        int variant = 0;
        bool idle = true;
        bool stopped = false;
        FrameAnim anim;

        void reset(Rng& rng);
        void flap();
        void update();
    };

    struct Button {
        std::string sprite;
        int x = 0;
        int y = 0;
        int w = 0;
        int h = 0;
        bool visible = false;
        bool pressed = false;

        bool contains(float px, float py) const;
    };

    enum class PanelState {
        Hidden,
        Slide,
        Count,
        Done
    };

    struct Sparkle {
        int x = 0;
        int y = 0;
        int age = 0;
        bool active = false;
    };

    // State helpers.
    void startGame();
    void beginPlayTransition();
    void beginDeath(bool fromPipe);
    void enterGameOver();
    void beginPanel();
    void finalizePanel();
    void flapBird();
    void updateButtons(bool allowPlay, bool allowScore, bool allowRate);
    void updateTitle();
    void updatePlaying();
    void updateDying();
    void updateGameOver();
    void updateSparkles();
    void autopilot();

    // Rendering helpers.
    void renderTitle();
    void renderWorld();
    void renderBird();
    void renderButtons();
    void renderPanel();
    void renderSparkles();
    void renderOverlays();
    void drawLargeNumber(int value, int centerX, int centerY, float alpha) const;
    void drawPanelNumber(int value, int rightX, int y, float alpha) const;
    int largeNumberWidth(int value) const;
    std::string digitsOf(int value) const;

    void saveBest() const;
    void saveBestValue(int value) const;
    int loadBest() const;
    void spawnSparkle();

    Atlas& atlas_;
    Audio& audio_;
    std::string savePath_;

    Phase phase_ = Phase::Splash;
    uint64_t tick_ = 0;
    int splashTimer_ = 0;
    Rng rng_;

    int best_ = 0;
    int score_ = 0;
    bool newBest_ = false;

    // Background + ground.
    std::string background_ = "bg_day";
    int landOffset_ = 0;
    int scrollSpeed_ = 2;

    // Bird.
    Bird bird_;

    // Pipes. The original game keeps three pipe slots and recycles them.
    int pipeX_[3] = {79, 236, 393};
    int pipeGap_[3] = {274, 274, 274};
    int warmup_ = 1;

    // Scene transitions.
    Tween blackFade_;
    bool blackActive_ = false;
    bool pendingStart_ = false;
    Tween whiteFade_;
    bool whiteActive_ = false;

    // "Get Ready" overlay.
    Tween readyFade_;
    bool readyVisible_ = false;
    int readyState_ = 0;  // 0 = fading in, 1 = ready, 2 = fading out

    // Delayed sounds (original engine schedules messages, not callbacks).
    int wingSoundTimer_ = -1;
    int dieSoundTimer_ = -1;
    int gameOverTimer_ = -1;

    // Game-over text.
    bool gameOverText_ = false;
    Tween gameOverAlpha_;
    float gameOverY_ = -1.0f;
    float gameOverVelocity_ = -2.0f;
    float gameOverAcceleration_ = 0.25f;

    // Score panel.
    PanelState panelState_ = PanelState::Hidden;
    Tween panelSlide_;
    Tween countTween_;
    float panelY_ = 504.0f;
    int panelBest_ = 0;
    int displayedScore_ = 0;
    int medal_ = -1;

    // Buttons.
    Button playButton_{"button_play"};
    Button scoreButton_{"button_score"};
    Button rateButton_{"button_rate"};

    // Sparkles around the medal.
    Sparkle sparkles_[10];
    int sparkleTimer_ = 0;

    // Demo autopilot.
    bool autopilot_ = false;
    int autopilotStopScore_ = -1;
    int autopilotCooldown_ = 0;
};

}  // namespace reflappy
