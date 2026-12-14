#include "game.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

namespace reflappy {

namespace {

constexpr int kScreenW = 288;
constexpr int kGroundY = 400;
constexpr int kBirdBox = 20;
constexpr int kBirdOffset = 14;
constexpr int kPipeW = 52;
constexpr int kPipeH = 320;
constexpr int kPipeGap = 96;
constexpr int kPipeSpacing = 157;
constexpr int kTitleBirdX = 134;
constexpr int kTitleBirdY = 218;
constexpr int kReadyY = 146;
constexpr int kTutorialY = 220;
constexpr int kPanelX = 25;
constexpr int kPanelRestY = 193;
constexpr int kPanelStartY = 504;
constexpr float kPi = 3.14159265f;

float easeOutCubic(float t) {
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

float easeOutQuint(float t) {
    const float u = 1.0f - t;
    return 1.0f - u * u * u * u * u;
}

float applyEase(int easing, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    switch (easing) {
        case 5:
            return easeOutCubic(t);
        case 11:
            return easeOutQuint(t);
        case 0:
        default:
            return t;
    }
}

int medalForScore(int score) {
    if (score >= 40) return 0;  // platinum
    if (score >= 30) return 1;  // gold
    if (score >= 20) return 2;  // silver
    if (score >= 10) return 3;  // bronze
    return -1;
}

}  // namespace

Game::Game(Atlas& atlas, Audio& audio, std::string savePath)
    : atlas_(atlas), audio_(audio), savePath_(std::move(savePath)) {
    best_ = loadBest();
    rng_.seed(static_cast<uint32_t>(SDL_GetTicks()) ^
              static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)));

    playButton_.w = atlas_.get("button_play").w;
    playButton_.h = atlas_.get("button_play").h;
    scoreButton_.w = atlas_.get("button_score").w;
    scoreButton_.h = atlas_.get("button_score").h;
    rateButton_.w = atlas_.get("button_rate").w;
    rateButton_.h = atlas_.get("button_rate").h;

    bird_.reset(rng_);
}

void Game::Tween::start(float a, float b, float seconds, int ease) {
    from = a;
    to = b;
    value = a;
    frame = 0;
    easing = ease;
    duration = std::max(1, static_cast<int>(std::lround(seconds * 60.0f)));
    active = true;
}

void Game::Tween::update() {
    if (!active) {
        return;
    }
    ++frame;
    const float t = std::min(1.0f, static_cast<float>(frame) / static_cast<float>(duration));
    value = from + (to - from) * applyEase(easing, t);
    if (frame >= duration) {
        active = false;
        value = to;
    }
}

void Game::FrameAnim::start(const int* values, int numberOfFrames, float fps, bool looping) {
    count = std::min(numberOfFrames, 12);
    for (int i = 0; i < count; ++i) {
        frames[i] = values[i];
    }
    index = 0;
    frameMs = 1000.0f / std::max(1.0f, fps);
    accumulator = 0.0f;
    loop = looping;
    done = false;
}

void Game::FrameAnim::update() {
    if (done && !loop) {
        return;
    }
    accumulator += 15.0f;  // the original engine advances animations by 15 "ms" per tick
    if (accumulator >= frameMs) {
        accumulator = 0.0f;
        ++index;
        if (index >= count) {
            if (loop) {
                index = 0;
            } else {
                index = 0;
                done = true;
            }
        }
    }
}

void Game::Bird::reset(Rng& rng) {
    x = 80;
    y = 246;
    velocity = 0.0f;
    acceleration = 1.0f;
    rotation = 0.0f;
    rotationVelocity = 0.0f;
    rotationAcceleration = 0.4f;
    bobAngle = 0;
    bobOffset = 0.0f;
    variant = rng.range(0, 3);
    idle = true;
    stopped = false;

    static const int autoFrames[] = {0, 1, 2, 1};
    anim.start(autoFrames, 4, 10.0f, true);
}

void Game::Bird::flap() {
    if (y >= 0 && !stopped) {
        static const int flapFrames[] = {0, 1, 2, 1, 0, 1, 2, 1, 0, 1, 2, 1};
        anim.start(flapFrames, 12, 30.0f, false);
        velocity = -5.0f;
        acceleration = 0.3f;
        rotationVelocity = -10.0f;
        rotationAcceleration = 0.4f;
    }
    idle = false;
}

void Game::Bird::update() {
    if (idle) {
        bobAngle += 8;
        if (bobAngle == 360) {
            bobAngle = 0;
        }
        bobOffset = std::sin(static_cast<float>(bobAngle) * kPi / 180.0f) * 4.0f;
        anim.update();
        return;
    }

    bobOffset = 0.0f;
    velocity += acceleration;
    if (velocity > 8.0f) {
        velocity = 8.0f;
    }
    y = static_cast<int>(static_cast<float>(y) + velocity);
    if (y > kGroundY - kBirdBox) {
        y = kGroundY - kBirdBox;
        acceleration = 0.0f;
        velocity = 0.0f;
    }

    rotation += rotationVelocity;
    rotationVelocity += rotationAcceleration;
    if (rotation < -20.0f) {
        rotation = -20.0f;
    }
    if (rotation > 90.0f) {
        rotation = 90.0f;
    }

    anim.update();
}

bool Game::Button::contains(float px, float py) const {
    return px >= static_cast<float>(x) && px <= static_cast<float>(x + w) &&
           py >= static_cast<float>(y) && py <= static_cast<float>(y + h);
}

void Game::skipSplash() {
    if (phase_ == Phase::Splash) {
        resetToTitle();
    }
}

void Game::setSeed(uint32_t seed) {
    rng_.seed(seed);
}

void Game::setAutopilot(bool enabled, int stopAtScore) {
    autopilot_ = enabled;
    autopilotStopScore_ = stopAtScore;
}

void Game::resetToTitle() {
    phase_ = Phase::Title;
    background_ = (rng_.range(0, 10) > 3) ? "bg_day" : "bg_night";
    landOffset_ = 0;
    scrollSpeed_ = 2;
    score_ = 0;
    newBest_ = false;
    bird_.reset(rng_);
    bird_.x = kTitleBirdX;
    bird_.y = kTitleBirdY;

    readyVisible_ = false;
    readyState_ = 0;
    gameOverText_ = false;
    gameOverAlpha_ = Tween{};
    panelState_ = PanelState::Hidden;
    panelY_ = kPanelStartY;
    displayedScore_ = 0;
    panelBest_ = best_;
    medal_ = -1;
    sparkleTimer_ = 0;
    for (auto& sparkle : sparkles_) {
        sparkle = Sparkle{};
    }

    wingSoundTimer_ = -1;
    dieSoundTimer_ = -1;
    gameOverTimer_ = -1;
    pendingStart_ = false;
    whiteActive_ = false;
    blackActive_ = true;
    blackFade_.start(1.0f, 0.0f, 0.5f, 5);

    playButton_.pressed = false;
    scoreButton_.pressed = false;
    rateButton_.pressed = false;
    updateButtons(true, true, true);
}

void Game::startGame() {
    phase_ = Phase::Playing;
    background_ = (rng_.range(0, 10) > 3) ? "bg_day" : "bg_night";
    landOffset_ = 0;
    scrollSpeed_ = 2;
    score_ = 0;
    newBest_ = false;
    bird_.reset(rng_);
    readyVisible_ = true;
    readyState_ = 0;
    readyFade_.start(0.0f, 1.0f, 0.5f, 0);
    gameOverText_ = false;
    gameOverAlpha_ = Tween{};
    panelState_ = PanelState::Hidden;
    panelY_ = kPanelStartY;
    displayedScore_ = 0;
    panelBest_ = best_;
    medal_ = -1;
    sparkleTimer_ = 0;
    for (auto& sparkle : sparkles_) {
        sparkle = Sparkle{};
    }

    wingSoundTimer_ = -1;
    dieSoundTimer_ = -1;
    gameOverTimer_ = -1;
    whiteActive_ = false;
    blackActive_ = true;
    blackFade_.start(1.0f, 0.0f, 0.5f, 5);
    warmup_ = 1;

    playButton_.pressed = false;
    scoreButton_.pressed = false;
    rateButton_.pressed = false;
    updateButtons(false, false, false);
}

void Game::beginPlayTransition() {
    if (pendingStart_) {
        return;
    }
    const bool allowed = phase_ == Phase::Title ||
                         (phase_ == Phase::GameOver && panelState_ == PanelState::Done);
    if (!allowed) {
        return;
    }
    audio_.play(Sfx::Swoosh);
    pendingStart_ = true;
    blackActive_ = true;
    blackFade_.start(0.0f, 1.0f, 0.5f, 5);
    updateButtons(false, false, false);
}

void Game::flapBird() {
    if (phase_ != Phase::Playing) {
        return;
    }
    if (scrollSpeed_ <= 0) {
        return;
    }
    const bool audible = bird_.y >= 0 && !bird_.stopped;
    bird_.flap();
    if (audible) {
        wingSoundTimer_ = 5;
    }
}

void Game::updateButtons(bool allowPlay, bool allowScore, bool allowRate) {
    playButton_.visible = allowPlay;
    playButton_.x = 20;
    playButton_.y = 340;
    scoreButton_.visible = allowScore;
    scoreButton_.x = 152;
    scoreButton_.y = 340;
    rateButton_.visible = allowRate;
    rateButton_.x = 107;
    rateButton_.y = 270;

    if (!allowPlay) playButton_.pressed = false;
    if (!allowScore) scoreButton_.pressed = false;
    if (!allowRate) rateButton_.pressed = false;
}

void Game::pointerDown(float x, float y) {
    if (phase_ == Phase::Splash || pendingStart_) {
        return;
    }

    auto pressIfInside = [&](Button& button) {
        if (button.visible && button.contains(x, y)) {
            button.pressed = true;
            return true;
        }
        return false;
    };
    if (pressIfInside(playButton_) || pressIfInside(scoreButton_) ||
        pressIfInside(rateButton_)) {
        return;
    }

    if (phase_ != Phase::Playing) {
        return;
    }

    // The APK keeps an invisible pause button at the top-left; its 20 px
    // touch margin swallows taps in that corner, even during "Get Ready".
    if (x >= -20.0f && x <= 46.0f && y >= -20.0f && y <= 48.0f) {
        return;
    }

    if (readyVisible_) {
        if (readyState_ == 1) {
            readyState_ = 2;
            readyFade_.start(1.0f, 0.0f, 0.5f, 0);
            bird_.idle = false;
            bird_.flap();
            wingSoundTimer_ = 5;
        }
        return;
    }

    flapBird();
}

void Game::pointerUp(float x, float y) {
    auto release = [&](Button& button) {
        if (!button.pressed) {
            return false;
        }
        const bool inside = button.contains(x, y);
        button.pressed = false;
        return inside;
    };

    const bool play = release(playButton_);
    const bool score = release(scoreButton_);
    const bool rate = release(rateButton_);

    if (play) {
        beginPlayTransition();
    }
    if (score && (phase_ == Phase::Title ||
                  (phase_ == Phase::GameOver && panelState_ == PanelState::Done))) {
        audio_.play(Sfx::Swoosh);
        const std::string message = "Best score: " + std::to_string(best_);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "ReFlappy", message.c_str(),
                                 nullptr);
    }
    if (rate && phase_ == Phase::Title) {
        SDL_OpenURL("https://www.amazon.com/gp/mas/dl/android?p=com.dotgears.flappybird");
    }
}

void Game::keyFlap() {
    if (pendingStart_ || phase_ == Phase::Splash) {
        return;
    }
    if (phase_ == Phase::Title) {
        beginPlayTransition();
    } else if (phase_ == Phase::Playing) {
        if (readyVisible_) {
            if (readyState_ == 1) {
                readyState_ = 2;
                readyFade_.start(1.0f, 0.0f, 0.5f, 0);
                bird_.idle = false;
                bird_.flap();
                wingSoundTimer_ = 5;
            }
        } else {
            flapBird();
        }
    }
}

void Game::keyStart() {
    if (phase_ == Phase::Title ||
        (phase_ == Phase::GameOver && panelState_ == PanelState::Done)) {
        beginPlayTransition();
    } else {
        keyFlap();
    }
}

void Game::update() {
    ++tick_;
    if (phase_ == Phase::Splash) {
        ++splashTimer_;
        if (splashTimer_ >= 120) {
            resetToTitle();
        }
        return;
    }

    if (autopilot_) {
        autopilot();
    }

    if (wingSoundTimer_ > 0) {
        if (--wingSoundTimer_ == 0) {
            audio_.play(Sfx::Wing);
        }
    }
    if (dieSoundTimer_ > 0) {
        if (--dieSoundTimer_ == 0) {
            audio_.play(Sfx::Die);
        }
    }
    if (gameOverTimer_ > 0) {
        if (--gameOverTimer_ == 0) {
            enterGameOver();
        }
    }

    blackFade_.update();
    if (pendingStart_ && blackFade_.done()) {
        pendingStart_ = false;
        startGame();
    }
    if (whiteActive_) {
        whiteFade_.update();
        if (whiteFade_.done()) {
            whiteActive_ = false;
        }
    }

    if (readyVisible_) {
        readyFade_.update();
        if (readyState_ == 0 && readyFade_.done()) {
            readyState_ = 1;
        } else if (readyState_ == 2 && readyFade_.done()) {
            readyVisible_ = false;
        }
    }

    switch (phase_) {
        case Phase::Title:
            updateTitle();
            break;
        case Phase::Playing:
            updatePlaying();
            break;
        case Phase::Dying:
            updateDying();
            break;
        case Phase::GameOver:
            updateGameOver();
            break;
        case Phase::Splash:
            break;
    }
}

void Game::updateTitle() {
    if (pendingStart_) {
        return;
    }
    // The land scrolls on the title screen even though the bird just bobs.
    landOffset_ -= scrollSpeed_;
    if (landOffset_ <= -24) {
        landOffset_ = 0;
    }
    bird_.x = kTitleBirdX;
    bird_.y = kTitleBirdY;
    bird_.update();
    updateButtons(true, true, true);
}

void Game::updatePlaying() {
    updateButtons(false, false, false);

    landOffset_ -= scrollSpeed_;
    if (landOffset_ <= -24) {
        landOffset_ = 0;
    }

    if (!bird_.idle) {
        for (int i = 0; i < 3; ++i) {
            pipeX_[i] -= scrollSpeed_;
        }

        if (scrollSpeed_ > 0 && warmup_ <= 0 &&
            (pipeX_[0] == bird_.x || pipeX_[0] == bird_.x - 1)) {
            ++score_;
            audio_.play(Sfx::Point);
        }

        if (pipeX_[0] < -kPipeW) {
            const int nextX0 = pipeX_[1];
            const int nextGap0 = pipeGap_[1];
            const int nextX1 = pipeX_[2];
            const int nextGap1 = pipeGap_[2];
            const int nextX2 = nextX1 + kPipeSpacing;
            const int nextGap2 = rng_.range(180, 360);

            pipeX_[0] = nextX0;
            pipeGap_[0] = nextGap0;
            pipeX_[1] = nextX1;
            pipeGap_[1] = nextGap1;
            pipeX_[2] = nextX2;
            pipeGap_[2] = nextGap2;

            if (warmup_ > 0) {
                --warmup_;
                if (warmup_ == 0) {
                    pipeX_[1] = -kPipeW;
                    pipeX_[0] = -kPipeW;
                }
            }
        }
    }

    bird_.update();

    if (scrollSpeed_ > 0 && bird_.y >= kGroundY - kBirdBox) {
        beginDeath(false);
        return;
    }

    if (warmup_ <= 0 && scrollSpeed_ > 0) {
        auto overlap = [](int x, int y, int w, int h, int ox, int oy, int ow, int oh) {
            return x + w >= ox && x <= ox + ow && y + h >= oy && y <= oy + oh;
        };
        for (int i = 0; i < 2; ++i) {
            const int x = pipeX_[i];
            const int gap = pipeGap_[i];
            if (overlap(bird_.x, bird_.y, kBirdBox, kBirdBox, x, gap - kPipeH - kPipeGap,
                        kPipeW, kPipeH) ||
                overlap(bird_.x, bird_.y, kBirdBox, kBirdBox, x, gap, kPipeW, kPipeH)) {
                beginDeath(true);
                return;
            }
        }
    }
}

void Game::beginDeath(bool fromPipe) {
    if (scrollSpeed_ == 0) {
        return;
    }
    phase_ = Phase::Dying;
    scrollSpeed_ = 0;
    bird_.idle = false;
    bird_.stopped = true;
    audio_.play(Sfx::Hit);
    whiteActive_ = true;
    whiteFade_.start(1.0f, 0.0f, 1.0f, 11);
    // The APK only schedules the "die" sound for pipe collisions; a ground
    // impact plays "hit" alone.
    dieSoundTimer_ = fromPipe ? 17 : -1;
    gameOverTimer_ = 34;
    updateButtons(false, false, false);
}

void Game::updateDying() {
    updateButtons(false, false, false);
    bird_.update();
}

void Game::enterGameOver() {
    phase_ = Phase::GameOver;
    gameOverText_ = true;
    gameOverAlpha_.start(0.0f, 1.0f, 1.0f, 11);
    gameOverY_ = -1.0f;
    gameOverVelocity_ = -2.0f;
    gameOverAcceleration_ = 0.25f;
    panelState_ = PanelState::Hidden;
    panelY_ = kPanelStartY;
    displayedScore_ = 0;
    panelBest_ = best_;
    medal_ = -1;
    newBest_ = false;
    updateButtons(false, false, false);
}

void Game::beginPanel() {
    panelState_ = PanelState::Slide;
    panelY_ = kPanelStartY;
    panelSlide_.start(kPanelStartY, kPanelRestY, 0.5f, 11);
    displayedScore_ = 0;
    panelBest_ = best_;
}

void Game::finalizePanel() {
    panelState_ = PanelState::Done;
    displayedScore_ = score_;
    newBest_ = score_ > best_;
    if (newBest_) {
        best_ = score_;
        saveBest();
    }
    panelBest_ = best_;
    medal_ = medalForScore(score_);
    sparkleTimer_ = 30;
    updateButtons(true, true, false);
}

void Game::updateGameOver() {
    bird_.update();

    if (gameOverY_ < 0.0f) {
        gameOverY_ += gameOverVelocity_;
        gameOverVelocity_ += gameOverAcceleration_;
        if (gameOverY_ >= 0.0f) {
            gameOverY_ = 0.0f;
        }
    }

    if (gameOverText_) {
        gameOverAlpha_.update();
        if (panelState_ == PanelState::Hidden && gameOverAlpha_.done()) {
            beginPanel();
        }
    }

    switch (panelState_) {
        case PanelState::Slide:
            panelSlide_.update();
            panelY_ = panelSlide_.value;
            if (panelSlide_.done()) {
                if (score_ > 0) {
                    panelState_ = PanelState::Count;
                    countTween_.start(0.0f, static_cast<float>(score_), 0.5f, 0);
                } else {
                    finalizePanel();
                }
            }
            break;
        case PanelState::Count:
            countTween_.update();
            displayedScore_ = static_cast<int>(countTween_.value);
            if (countTween_.done()) {
                finalizePanel();
            }
            break;
        case PanelState::Done:
            break;
        case PanelState::Hidden:
            break;
    }

    if (panelState_ == PanelState::Done && medal_ >= 0) {
        if (--sparkleTimer_ <= 0) {
            sparkleTimer_ = 30;
            spawnSparkle();
        }
    }
    updateSparkles();
    updateButtons(panelState_ == PanelState::Done, panelState_ == PanelState::Done, false);
}

void Game::spawnSparkle() {
    for (auto& sparkle : sparkles_) {
        if (!sparkle.active) {
            sparkle.x = kPanelX + 32 - 3 + rng_.range(0, 44 + 6);
            sparkle.y = kPanelRestY + 44 - 3 + rng_.range(0, 44 + 6);
            sparkle.age = 0;
            sparkle.active = true;
            return;
        }
    }
}

void Game::updateSparkles() {
    for (auto& sparkle : sparkles_) {
        if (!sparkle.active) {
            continue;
        }
        ++sparkle.age;
        if (sparkle.age >= 35) {
            sparkle.active = false;
        }
    }
}

void Game::autopilot() {
    if (phase_ != Phase::Playing) {
        return;
    }
    if (readyVisible_) {
        if (readyState_ == 1) {
            readyState_ = 2;
            readyFade_.start(1.0f, 0.0f, 0.5f, 0);
            bird_.idle = false;
            bird_.flap();
            wingSoundTimer_ = 5;
            autopilotCooldown_ = 8;
        }
        return;
    }
    if (autopilotStopScore_ >= 0 && score_ >= autopilotStopScore_) {
        return;
    }
    if (autopilotCooldown_ > 0) {
        --autopilotCooldown_;
    }

    int targetGap = 274;
    if (warmup_ <= 0) {
        // Pipes are kept sorted left to right. Aim for the first one whose
        // right edge has not passed the bird's left edge yet.
        for (int i = 0; i < 3; ++i) {
            if (pipeX_[i] + kPipeW >= bird_.x) {
                targetGap = pipeGap_[i];
                break;
            }
        }
    }
    const int gapCenter = targetGap - kPipeGap / 2;
    const int desiredY = gapCenter - kBirdBox / 2;

    if (autopilotCooldown_ == 0 && bird_.y > desiredY + 18) {
        flapBird();
        autopilotCooldown_ = 7;
    }
}

std::string Game::digitsOf(int value) const {
    if (value <= 0) {
        return "0";
    }
    std::string result;
    while (value > 0) {
        result.push_back(static_cast<char>('0' + value % 10));
        value /= 10;
    }
    std::reverse(result.begin(), result.end());
    return result;
}

int Game::largeNumberWidth(int value) const {
    const std::string digits = digitsOf(value);
    int width = 0;
    for (char digit : digits) {
        width += (digit == '1') ? 16 : 24;
        width -= 4;
    }
    return width;
}

void Game::drawLargeNumber(int value, int centerX, int centerY, float alpha) const {
    const std::string digits = digitsOf(value);
    int x = centerX - (largeNumberWidth(value) + 2) / 2;
    const int y = centerY - 44 / 2;
    for (char digit : digits) {
        const int d = digit - '0';
        const std::string name = "font_0" + std::to_string(48 + d);
        atlas_.draw(name, static_cast<float>(x), static_cast<float>(y), alpha);
        x += (d == 1) ? 16 : 24;
        x -= 4;
    }
}

void Game::drawPanelNumber(int value, int rightX, int y, float alpha) const {
    const std::string digits = digitsOf(value);
    int x = rightX - static_cast<int>(digits.size()) * 16;
    for (char digit : digits) {
        const std::string name = std::string("number_score_0") + digit;
        atlas_.draw(name, static_cast<float>(x), static_cast<float>(y), alpha);
        x += 16;
    }
}

void Game::render() {
    // Background is drawn for every non-splash screen.
    if (phase_ == Phase::Splash) {
        atlas_.drawImage("splash", 0.0f, 0.0f, 288.0f, 512.0f, 1.0f);
        renderOverlays();
        return;
    }

    atlas_.draw(background_, 0.0f, 0.0f);

    if (phase_ == Phase::Title) {
        renderTitle();
    } else {
        renderWorld();
    }

    renderPanel();
    renderSparkles();
    renderOverlays();
}

void Game::renderTitle() {
    bird_.x = kTitleBirdX;
    bird_.y = kTitleBirdY;

    atlas_.draw("title", 55.0f, 150.0f);
    renderBird();
    atlas_.draw("land", static_cast<float>(landOffset_), 400.0f);
    atlas_.draw("brand_copyright", 81.0f, 418.0f);
    renderButtons();
}

void Game::renderWorld() {
    if (warmup_ <= 0) {
        for (int i = 0; i < 3; ++i) {
            if (i == 2 && pipeX_[2] >= kScreenW) {
                continue;
            }
            const int x = pipeX_[i];
            const int gap = pipeGap_[i];
            atlas_.draw("pipe_up", static_cast<float>(x), static_cast<float>(gap));
            atlas_.draw("pipe_down", static_cast<float>(x),
                        static_cast<float>(gap - kPipeH - kPipeGap));
        }
    }

    if (gameOverText_) {
        if (gameOverAlpha_.value > 0.0f) {
            atlas_.draw("text_game_over", 42.0f,
                        std::floor(gameOverY_) + 130.0f, gameOverAlpha_.value);
        }
    } else {
        drawLargeNumber(score_, 144, 100, 1.0f);
    }

    renderBird();
    atlas_.draw("land", static_cast<float>(landOffset_), 400.0f);

    if (readyVisible_ && readyFade_.value > 0.0f) {
        atlas_.draw("text_ready", 46.0f, static_cast<float>(kReadyY),
                    readyFade_.value);
        atlas_.draw("tutorial", 87.0f, static_cast<float>(kTutorialY),
                    readyFade_.value);
    }

    renderButtons();
}

void Game::renderBird() {
    int frame = 1;
    if (!bird_.anim.done) {
        frame = bird_.anim.current();
    }
    const std::string sprite = "bird" + std::to_string(bird_.variant) + "_" +
                               std::to_string(frame);
    atlas_.draw(sprite, static_cast<float>(bird_.x - kBirdOffset),
                static_cast<float>(bird_.y - kBirdOffset) + bird_.bobOffset, 1.0f,
                bird_.rotation);
}

void Game::renderButtons() {
    auto drawButton = [&](const Button& button) {
        if (!button.visible) {
            return;
        }
        const float offset = button.pressed ? 2.0f : 0.0f;
        atlas_.draw(button.sprite, static_cast<float>(button.x),
                    static_cast<float>(button.y) + offset);
    };
    drawButton(playButton_);
    drawButton(scoreButton_);
    drawButton(rateButton_);
}

void Game::renderPanel() {
    if (panelState_ == PanelState::Hidden) {
        return;
    }
    const int y = static_cast<int>(std::lround(panelY_));
    atlas_.draw("score_panel", static_cast<float>(kPanelX), static_cast<float>(y));
    drawPanelNumber(displayedScore_, kPanelX + 210, y + 36, 1.0f);
    drawPanelNumber(panelBest_, kPanelX + 210, y + 78, 1.0f);
    if (newBest_) {
        atlas_.draw("new", static_cast<float>(kPanelX + 142),
                    static_cast<float>(y + 60));
    }
    if (medal_ >= 0) {
        atlas_.draw("medals_" + std::to_string(medal_),
                    static_cast<float>(kPanelX + 32), static_cast<float>(y + 44));
    }
}

void Game::renderSparkles() {
    for (const auto& sparkle : sparkles_) {
        if (!sparkle.active) {
            continue;
        }
        static const int frames[5] = {0, 1, 2, 1, 0};
        const int frame = std::min(4, sparkle.age / 7);
        atlas_.draw("blink_0" + std::to_string(frames[frame]),
                    static_cast<float>(sparkle.x - 4), static_cast<float>(sparkle.y - 4),
                    1.0f);
    }
}

void Game::renderOverlays() {
    if (blackActive_ && blackFade_.value > 0.0f) {
        atlas_.draw("black", 0.0f, 0.0f, blackFade_.value, 0.0f,
                    288.0f / 32.0f, 512.0f / 32.0f);
    }
    if (whiteActive_ && whiteFade_.value > 0.0f) {
        atlas_.draw("white", 0.0f, 0.0f, whiteFade_.value, 0.0f,
                    288.0f / 32.0f, 512.0f / 32.0f);
    }
}

int Game::loadBest() const {
    if (savePath_.empty()) {
        return 0;
    }
    std::ifstream in(savePath_);
    int value = 0;
    if (in >> value && value > 0) {
        return value;
    }
    return 0;
}

void Game::saveBest() const { saveBestValue(best_); }

void Game::saveBestValue(int value) const {
    if (savePath_.empty()) {
        return;
    }
    std::error_code error;
    std::filesystem::path path(savePath_);
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    std::ofstream out(savePath_, std::ios::trunc);
    if (out) {
        out << value << "\n";
    }
}

}  // namespace reflappy
