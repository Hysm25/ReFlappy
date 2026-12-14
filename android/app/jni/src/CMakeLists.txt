cmake_minimum_required(VERSION 3.16)

project(ReFlappy C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The Android project reuses the desktop sources directly instead of keeping a
# second copy in app/jni/src.
set(REFLAPPY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../..")

add_library(main SHARED
    "${REFLAPPY_ROOT}/src/assets.cpp"
    "${REFLAPPY_ROOT}/src/game.cpp"
    "${REFLAPPY_ROOT}/src/main.cpp"
    "${REFLAPPY_ROOT}/third_party/stb_vorbis.c"
)

set_source_files_properties(
    "${REFLAPPY_ROOT}/third_party/stb_vorbis.c"
    PROPERTIES COMPILE_OPTIONS "-w"
)

target_include_directories(main PRIVATE
    "${REFLAPPY_ROOT}/src"
    "${REFLAPPY_ROOT}/third_party"
)

target_link_libraries(main PRIVATE SDL3::SDL3)
