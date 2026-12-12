cmake_minimum_required(VERSION 3.18)
project(LiorEngine VERSION 0.5 LANGUAGES C CXX)

# Bundled upstream source archive keeps the repository browser focused on engine code.
# Expand locally before configuring; no download or credentials required.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui/imgui.h")
    file(ARCHIVE_EXTRACT INPUT "${CMAKE_CURRENT_SOURCE_DIR}/vendor.zip"
         DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/vendor")
endif()

set(ENGINE_SOURCES
    src/main.cpp
    src/arena_player.cpp
    src/gl.cpp
    src/shader.cpp
    src/mesh.cpp
    src/mesh_import.cpp
    src/assets.cpp
    src/scene.cpp
    src/scene_document.cpp
    src/window.cpp
    src/renderer.cpp
    src/ai_client.cpp
    src/script.cpp
    src/editor.cpp)

# Lua 5.4 (embarcado — sem lua.c/luac.c, que sao os executaveis)
# Biblioteca separada SEM -I src, para nao conflitar o <math.h> do sistema
# com o src/math.h do projeto.
file(GLOB LUA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/vendor/lua/*.c)
list(FILTER LUA_SOURCES EXCLUDE REGEX "/(lua|luac)\\.c$")

set(IMGUI_SOURCES
    vendor/imgui/imgui.cpp
    vendor/imgui/imgui_demo.cpp
    vendor/imgui/imgui_draw.cpp
    vendor/imgui/imgui_tables.cpp
    vendor/imgui/imgui_widgets.cpp
    vendor/imgui/backends/imgui_impl_win32.cpp
    vendor/imgui/backends/imgui_impl_opengl3.cpp
    vendor/imgui/misc/cpp/imgui_stdlib.cpp)

add_library(LiorLua STATIC ${LUA_SOURCES})
target_include_directories(LiorLua PUBLIC vendor/lua)
if(MSVC)
    target_compile_options(LiorLua PRIVATE /w)
else()
    target_compile_options(LiorLua PRIVATE -w)
endif()

add_executable(LiorEngine WIN32 ${ENGINE_SOURCES} ${IMGUI_SOURCES})

target_compile_features(LiorEngine PRIVATE cxx_std_20)
target_include_directories(LiorEngine PRIVATE
    src
    vendor
    vendor/lua
    vendor/imgui
    vendor/imgui/backends
    vendor/imgui/misc/cpp)
target_link_libraries(LiorEngine PRIVATE LiorLua user32 gdi32 opengl32 winhttp dwmapi shell32 comdlg32)

# ImGui e libs de terceiros compilam sem avisos
if(MSVC)
    set_source_files_properties(${IMGUI_SOURCES} PROPERTIES COMPILE_OPTIONS "/w")
else()
    set_source_files_properties(${IMGUI_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
endif()

if(MSVC)
    target_compile_options(LiorEngine PRIVATE /W4 /EHsc /utf-8)
else()
    target_compile_options(LiorEngine PRIVATE -Wall -Wextra)
endif()
if(MINGW)
    # -municode: entry point wWinMain | -static: exe unico, sem DLLs do runtime
    target_link_options(LiorEngine PRIVATE -municode -static -static-libgcc -static-libstdc++)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(scene_document_test tests/scene_document_test.cpp src/scene_document.cpp)
  target_include_directories(scene_document_test PRIVATE src)
  target_compile_features(scene_document_test PRIVATE cxx_std_20)
  add_test(NAME scene_document_regression COMMAND scene_document_test)
endif()
