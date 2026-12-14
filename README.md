# ReFlappy

Native **SDL3** port of **Flappy Bird 1.3** (`com.dotgears.flappybird`) for Linux desktop
and Android, written in C++17. The original APK is used only as a reference and as the
source of the graphics and sound assets.

## Status

Playable: splash, title screen, start fade, "Get Ready" overlay, gameplay, death
sequence, score panel, medals, sparkles and best-score persistence are implemented.
Resize or maximize the window (or press F11) to scale the game proportionally; the
original 288×512 aspect ratio is preserved and the canvas stays centered.
See the companion Obsidian vault notes (`Vault/ReFlappy` in the same Documents
workspace) for the full English documentation.

## Dependencies

- C++17 compiler (`g++` or `clang++`)
- `make`
- SDL3 development files (`pkg-config --cflags --libs sdl3`)
- `stb_image.h` and `stb_vorbis.c` are bundled in `third_party/`, so no SDL3_image or
  SDL3_mixer is required.

The original APK is not included in this repository. The extracted assets in
`assets/` are enough to build and run; the APK is only needed to repeat the
reverse-engineering analysis described in the documentation.

On Arch Linux:

```sh
sudo pacman -S base-devel sdl3
```

On Debian/Ubuntu the package is usually `libsdl3-dev`.

## Linux build and run

```sh
make            # builds build/ReFlappy
make run        # builds and launches
make install    # installs to /usr/local (PREFIX can be overridden)
make demo       # renders deterministic screenshots into build/*.bmp
```

Assets are looked up in this order: `$REFLAPPY_ASSETS`, `./assets`, paths relative to
the executable (`assets`, `../assets`, `../../assets`, `../share/ReFlappy/assets`),
`/usr/share/ReFlappy/assets`, `/usr/local/share/ReFlappy/assets`.

The high score is stored in `$XDG_DATA_HOME/ReFlappy/highscore.txt`
(`~/.local/share/ReFlappy/highscore.txt` by default). Override the directory with
`--data-dir DIR` or `$REFLAPPY_DATA_DIR`. On Android it is stored in the app's private
files directory returned by `SDL_GetPrefPath`.

## Controls

| Input | Action |
| --- | --- |
| Left click / tap | Flap, press buttons |
| Space / Up / Z / W | Flap |
| Enter | Start / flap |
| M | Mute |
| F11 | Toggle fullscreen |
| Esc | Quit |

The native replacement for the Google Play-only buttons:

- **Score** shows the local best score in a message box.
- **Rate** opens the original store listing in the browser.

## Options

```
--assets DIR       asset directory
--scale N          initial window scale (1-4)
--fullscreen       start fullscreen
--no-audio         disable sound
--seed N           deterministic random seed
--skip-splash      skip the splash screen
--data-dir DIR     high-score directory
--demo NAME        splash | title | ready | play | gameover
--screenshot FILE  save the last frame as BMP
--frames N         run N fixed updates, then exit
--autoplay         use the built-in demo autopilot
--auto-score N     stop flapping after N points in autopilot
--headless         SDL offscreen video driver
--verbose          print state while running
```

The demo options are developer tools for regression screenshots; they are not part of
the normal game flow.

## Android build

The `android/` directory contains the official SDL3 Android project template wired to
this repository. The same `src/` and `assets/` are used for both Linux and Android; no
second copy is kept. SDL3 (`release-3.4.22`) is fetched by `android/prepare.sh` and is
not committed.

Requirements: JDK 17, Android SDK 35, NDK `28.2.13676358`, CMake 3.22.1, and the
Gradle wrapper bundled in `android/`.

```sh
./android/prepare.sh
cd android
./gradlew assembleDebug
```

The debug-signed APK is written to `android/app/build/outputs/apk/debug/app-debug.apk`.
GitHub Actions runs the same build on every push and pull request (`.github/workflows/android.yml`)
and uploads it as the `ReFlappy-android-debug` artifact. The APK targets Android 5.0
(API 21) and later, is portrait-only, and includes `arm64-v8a`, `armeabi-v7a`, and
`x86_64`.

On Android, assets are read from the APK through `SDL_IOFromFile` and the high score is
saved in the app's private files directory (`SDL_GetPrefPath`).

## Layout

```
ReFlappy/
├── .github/workflows/android.yml
├── Makefile
├── README.md
├── android/              SDL3 Android project (Gradle, Java shim, CMake)
├── assets/
│   ├── atlas.txt
│   ├── gfx/atlas.png, splash.png, icon.png
│   └── sounds/*.ogg
├── src/
│   ├── assets.hpp/.cpp   atlas, image loading, OGG decoding and software mixer
│   ├── game.hpp/.cpp     state machine, physics, rendering, score panel
│   └── main.cpp          CLI, SDL window, event loop, screenshots, demo driver
└── third_party/
    ├── stb_image.h
    └── stb_vorbis.c
```

## Credits

- Original game, graphics and sounds: **DotGears** (Nguyễn Hà Đông).
- This is a non-commercial fan port for preservation and learning. All original
  assets remain the property of their owners.
- PNG decoding: `stb_image` (public domain / MIT).
- OGG Vorbis decoding: `stb_vorbis` (public domain / MIT).
