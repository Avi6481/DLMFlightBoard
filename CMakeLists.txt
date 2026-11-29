cmake_minimum_required(VERSION 3.20)
project(DLMFlightBoard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static C++ runtime: the TV PC needs no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(DLMFlightBoard WIN32
    src/main.cpp
    src/AeroApi.cpp
    src/Common.cpp
    src/Style.cpp
    src/Config.cpp
    src/Demo.cpp
    src/Extras.cpp
    src/Http.cpp
    src/Icons.cpp
    src/Json.cpp
    src/Lang.cpp
    src/MapData.cpp
    src/News.cpp
    src/Renderer.cpp
    src/Roads.cpp
    src/Scene.cpp
    src/Tracker.cpp
    src/Traffic.cpp
    src/Weather.cpp
    res/app.rc
)

target_compile_definitions(DLMFlightBoard PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(DLMFlightBoard PRIVATE /W4 /permissive- /utf-8 /MP /wd4100)
target_link_libraries(DLMFlightBoard PRIVATE d3d11 dxgi d2d1 dwrite windowscodecs winhttp ole32 shell32 user32)

# Ship the basemap next to the exe; copy the config only if it isn't there yet so
# edits made on the TV PC are never overwritten by a rebuild.
add_custom_command(TARGET DLMFlightBoard POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:DLMFlightBoard>/assets
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/config -DDST=$<TARGET_FILE_DIR:DLMFlightBoard>/config
            -P ${CMAKE_SOURCE_DIR}/cmake/copy_if_missing.cmake
)
