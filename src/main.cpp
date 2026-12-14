// ReFlappy - native SDL3 port of the original Flappy Bird 1.3 (Android).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets.hpp"
#include "game.hpp"

namespace {

struct Options {
    std::string assets;
    std::string demo;
    std::string screenshot;
    std::string dataDir;
    int frames = -1;
    int scale = 0;
    int seed = -1;
    int autoScore = -1;
    bool autoplay = false;
    bool headless = false;
    bool fullscreen = false;
    bool noAudio = false;
    bool skipSplash = false;
    bool verbose = false;
};

bool fileExists(const std::string& path) {
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

int parseIntOption(const char* name, const std::string& text) {
    try {
        size_t end = 0;
        const int value = std::stoi(text, &end);
        if (end != text.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return value;
    } catch (const std::exception&) {
        std::fprintf(stderr, "ReFlappy: invalid value for %s: '%s'\n", name, text.c_str());
        std::exit(2);
    }
}

std::string findAssetDir() {
    if (const char* env = std::getenv("REFLAPPY_ASSETS")) {
        if (fileExists(std::string(env) + "/atlas.txt")) {
            return env;
        }
    }

    std::vector<std::string> candidates;
    candidates.push_back("assets");
    if (const char* base = SDL_GetBasePath()) {
        const std::string basePath(base);
        candidates.push_back(basePath + "assets");
        candidates.push_back(basePath + "../assets");
        candidates.push_back(basePath + "../../assets");
        candidates.push_back(basePath + "../share/ReFlappy/assets");
    }
    candidates.push_back("/usr/share/ReFlappy/assets");
    candidates.push_back("/usr/local/share/ReFlappy/assets");

    for (const auto& candidate : candidates) {
        if (fileExists(candidate + "/atlas.txt")) {
            return candidate;
        }
    }
    return "assets";
}

std::string defaultDataDir() {
    if (const char* env = std::getenv("REFLAPPY_DATA_DIR")) {
        return env;
    }
#ifdef SDL_PLATFORM_ANDROID
    // Android has no writable HOME; use the app's private files directory.
    if (char* pref = SDL_GetPrefPath("Hysm25", "ReFlappy")) {
        std::string dir(pref);
        SDL_free(pref);
        if (!dir.empty()) {
            return dir;
        }
    }
#endif
    if (const char* xdg = std::getenv("XDG_DATA_HOME")) {
        return std::string(xdg) + "/ReFlappy";
    }
    if (const char* home = std::getenv("HOME")) {
        return std::string(home) + "/.local/share/ReFlappy";
    }
    return ".";
}

void printUsage(const char* program) {
    std::printf(
        "ReFlappy - native Flappy Bird port\n"
        "\n"
        "Usage: %s [options]\n"
        "  --assets DIR       asset directory (default: ./assets)\n"
        "  --scale N          initial window scale (default: auto, 1-4)\n"
        "  --fullscreen       start in fullscreen\n"
        "  --no-audio         disable sound\n"
        "  --seed N           deterministic random seed\n"
        "  --skip-splash      skip the DotGears splash screen\n"
        "  --data-dir DIR     high-score directory (default: XDG data dir)\n"
        "\n"
        "Developer / verification options:\n"
        "  --demo NAME        title | ready | play | gameover | splash\n"
        "  --screenshot FILE  save the final frame as a BMP image\n"
        "  --frames N         run N fixed 60 Hz updates, then exit\n"
        "  --autoplay         let the built-in autopilot play\n"
        "  --auto-score N     autopilot stops flapping after N points\n"
        "  --headless         use SDL's offscreen video driver\n"
        "  --verbose          print state while running\n"
        "\n"
        "Controls: Space / Up / click / tap = flap, Enter = start, Esc = quit,\n"
        "          F11 = fullscreen, M = mute\n",
        program);
}

Options parseArgs(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto value = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "ReFlappy: %s needs a value\n", name);
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--assets") {
            options.assets = value("--assets");
        } else if (arg == "--demo") {
            options.demo = value("--demo");
            options.headless = true;
        } else if (arg == "--screenshot") {
            options.screenshot = value("--screenshot");
        } else if (arg == "--frames") {
            options.frames = parseIntOption("--frames", value("--frames"));
            options.headless = true;
        } else if (arg == "--scale") {
            options.scale = parseIntOption("--scale", value("--scale"));
        } else if (arg == "--seed") {
            options.seed = parseIntOption("--seed", value("--seed"));
        } else if (arg == "--auto-score") {
            options.autoScore = parseIntOption("--auto-score", value("--auto-score"));
        } else if (arg == "--autoplay") {
            options.autoplay = true;
        } else if (arg == "--data-dir") {
            options.dataDir = value("--data-dir");
        } else if (arg == "--headless") {
            options.headless = true;
        } else if (arg == "--fullscreen") {
            options.fullscreen = true;
        } else if (arg == "--no-audio") {
            options.noAudio = true;
        } else if (arg == "--skip-splash") {
            options.skipSplash = true;
        } else if (arg == "--verbose") {
            options.verbose = true;
        } else if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            std::exit(0);
        } else {
            std::fprintf(stderr, "ReFlappy: unknown option %s\n", arg.c_str());
            printUsage(argv[0]);
            std::exit(2);
        }
    }
    return options;
}

void saveScreenshot(SDL_Renderer* renderer, const std::string& path) {
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    if (!surface) {
        SDL_Log("ReFlappy: screenshot failed: %s", SDL_GetError());
        return;
    }
    if (SDL_SaveBMP(surface, path.c_str())) {
        SDL_Log("ReFlappy: screenshot saved to %s", path.c_str());
    } else {
        SDL_Log("ReFlappy: could not save screenshot: %s", SDL_GetError());
    }
    SDL_DestroySurface(surface);
}

int chooseScale() {
    SDL_DisplayID display = SDL_GetPrimaryDisplay();
    SDL_Rect bounds{};
    if (display && SDL_GetDisplayBounds(display, &bounds)) {
        return bounds.h >= 1024 ? 2 : 1;
    }
    return 2;
}

void click(reflappy::Game& game, float x, float y) {
    game.pointerDown(x, y);
    game.pointerUp(x, y);
}

void trace(const reflappy::Game& game, int frame) {
    std::printf("frame=%4d phase=%d score=%d birdY=%3d warmup=%d "
                "pipes=[%d@%d,%d@%d,%d@%d]\n",
                frame, static_cast<int>(game.phase()), game.score(), game.birdY(),
                game.warmup(), game.pipeX(0), game.pipeGap(0), game.pipeX(1),
                game.pipeGap(1), game.pipeX(2), game.pipeGap(2));
}

void prepareReady(reflappy::Game& game) {
    game.skipSplash();
    for (int i = 0; i < 40; ++i) {
        game.update();  // Title screen fade-in.
    }
    click(game, 78.0f, 375.0f);  // Play button on the title screen.
    for (int i = 0; i < 40; ++i) {
        game.update();  // Fade to black, then enter the ready screen.
    }
    for (int i = 0; i < 35; ++i) {
        game.update();  // Ready overlay fade-in.
    }
}

}  // namespace

int main(int argc, char** argv) {
    Options options = parseArgs(argc, argv);

    if (options.headless) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        std::fprintf(stderr, "ReFlappy: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    if (!options.noAudio) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            SDL_Log("ReFlappy: audio subsystem unavailable: %s", SDL_GetError());
            options.noAudio = true;
        }
    }

    const std::string assetDir = options.assets.empty() ? findAssetDir() : options.assets;
    const std::string dataDir = options.dataDir.empty() ? defaultDataDir() : options.dataDir;
    std::error_code error;
    std::filesystem::create_directories(dataDir, error);
    const std::string savePath = dataDir + "/highscore.txt";

    int windowScale = options.scale > 0 ? std::clamp(options.scale, 1, 4) : chooseScale();
    if (options.headless) {
        windowScale = 1;
    }
    const int windowWidth = 288 * windowScale;
    const int windowHeight = 512 * windowScale;
    SDL_WindowFlags windowFlags = SDL_WINDOW_RESIZABLE;
    if (options.headless) {
        windowFlags |= SDL_WINDOW_HIDDEN;
    }
    if (options.fullscreen) {
        windowFlags |= SDL_WINDOW_FULLSCREEN;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("ReFlappy", windowWidth, windowHeight, windowFlags,
                                     &window, &renderer)) {
        std::fprintf(stderr, "ReFlappy: could not create window: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetDefaultTextureScaleMode(renderer, SDL_SCALEMODE_NEAREST);
    SDL_SetRenderLogicalPresentation(renderer, 288, 512,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(renderer, options.headless ? 0 : 1);
    reflappy::setWindowIcon(window, assetDir + "/gfx/icon.png");

    reflappy::Atlas atlas;
    if (!atlas.load(renderer, assetDir)) {
        std::fprintf(stderr, "ReFlappy: could not load assets from '%s'\n", assetDir.c_str());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    atlas.loadImage("splash", assetDir + "/gfx/splash.png");

    reflappy::Audio audio;
    if (!options.noAudio) {
        if (!audio.init(assetDir)) {
            options.noAudio = true;
        }
    }

    reflappy::Game game(atlas, audio, savePath);
    if (options.seed >= 0) {
        game.setSeed(static_cast<uint32_t>(options.seed));
    }
    if (options.skipSplash) {
        game.skipSplash();
    }

    const bool demoMode = !options.demo.empty();
    if (demoMode) {
        if (options.demo == "splash") {
            for (int i = 0; i < 5; ++i) game.update();
        } else if (options.demo == "title") {
            game.skipSplash();
            for (int i = 0; i < 40; ++i) game.update();
        } else if (options.demo == "ready") {
            prepareReady(game);
        } else if (options.demo == "play") {
            prepareReady(game);
            game.setAutopilot(true, options.autoScore);
            if (options.verbose) trace(game, 0);
            const int frames = options.frames > 0 ? options.frames : 420;
            for (int i = 0; i < frames; ++i) {
                game.update();
                if (options.verbose && (i % 30 == 0)) trace(game, i);
            }
        } else if (options.demo == "gameover") {
            prepareReady(game);
            game.setAutopilot(true, options.autoScore >= 0 ? options.autoScore : 12);
            for (int i = 0; i < 6000; ++i) {
                game.update();
                if (options.verbose && (i % 60 == 0)) trace(game, i);
                if (game.phase() == reflappy::Phase::GameOver && game.panelDone() &&
                    game.tick() > 60) {
                    for (int j = 0; j < 90; ++j) game.update();
                    break;
                }
            }
        } else {
            std::fprintf(stderr, "ReFlappy: unknown demo '%s'\n", options.demo.c_str());
            return 2;
        }

        game.render();
        if (!options.screenshot.empty()) {
            saveScreenshot(renderer, options.screenshot);
        }
        std::printf("ReFlappy demo=%s phase=%d score=%d best=%d birdY=%d\n",
                    options.demo.c_str(), static_cast<int>(game.phase()), game.score(),
                    game.best(), game.birdY());
        audio.shutdown();
        atlas.shutdown();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }

    if (options.autoplay) {
        game.setAutopilot(true, options.autoScore);
    }

    bool running = true;
    if (options.frames >= 0) {
        for (int i = 0; i < options.frames; ++i) {
            game.update();
            if (options.verbose && (i % 60 == 0)) {
                SDL_Log("frame %d phase=%d score=%d birdY=%d", i,
                        static_cast<int>(game.phase()), game.score(), game.birdY());
            }
        }
        game.render();
        if (!options.screenshot.empty()) {
            saveScreenshot(renderer, options.screenshot);
        }
        audio.shutdown();
        atlas.shutdown();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }

    Uint64 last = SDL_GetTicksNS();
    double accumulator = 0.0;
    constexpr double kStep = 1.0 / 60.0;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
                case SDL_EVENT_QUIT:
                    running = false;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (event.key.repeat) {
                        break;
                    }
                    switch (event.key.key) {
                        case SDLK_ESCAPE:
                            running = false;
                            break;
                        case SDLK_SPACE:
                        case SDLK_UP:
                        case SDLK_Z:
                        case SDLK_W:
                            game.keyFlap();
                            break;
                        case SDLK_RETURN:
                            game.keyStart();
                            break;
                        case SDLK_F11: {
                            const bool isFullscreen =
                                (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
                            SDL_SetWindowFullscreen(window, !isFullscreen);
                            break;
                        }
                        case SDLK_M:
                            audio.setEnabled(!audio.enabled());
                            break;
                        default:
                            break;
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP: {
                    if (event.button.button != SDL_BUTTON_LEFT) {
                        break;
                    }
                    float logicalX = 0.0f;
                    float logicalY = 0.0f;
                    SDL_RenderCoordinatesFromWindow(renderer, event.button.x, event.button.y,
                                                    &logicalX, &logicalY);
                    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                        game.pointerDown(logicalX, logicalY);
                    } else {
                        game.pointerUp(logicalX, logicalY);
                    }
                    break;
                }
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_UP: {
                    int width = 0;
                    int height = 0;
                    SDL_GetWindowSize(window, &width, &height);
                    float logicalX = 0.0f;
                    float logicalY = 0.0f;
                    SDL_RenderCoordinatesFromWindow(renderer, event.tfinger.x * width,
                                                    event.tfinger.y * height, &logicalX,
                                                    &logicalY);
                    if (event.type == SDL_EVENT_FINGER_DOWN) {
                        game.pointerDown(logicalX, logicalY);
                    } else {
                        game.pointerUp(logicalX, logicalY);
                    }
                    break;
                }
                default:
                    break;
            }
        }

        const Uint64 now = SDL_GetTicksNS();
        double frameTime = static_cast<double>(now - last) / 1000000000.0;
        last = now;
        if (frameTime > 0.25) {
            frameTime = 0.25;
        }
        accumulator += frameTime;
        while (accumulator >= kStep) {
            game.update();
            accumulator -= kStep;
        }

        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        game.render();
        SDL_RenderPresent(renderer);
    }

    audio.shutdown();
    atlas.shutdown();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
