# Lior Engine 0.5

Windows 3D editor and player by Fernando Vidal Porto. C++20, Win32, OpenGL 3.3, Dear ImGui and embedded Lua 5.4.

## Try the demo
[Download the Windows demo](downloads/Lior-0.5-Windows.zip?raw=true), extract the entire archive, then run `LiorEngine.exe`.
Open `examples/Setor07/setor07.json` with Ctrl+O. F5 toggles play; the File menu can start a separate player window.
Player controls: WASD, mouse look, Shift to sprint, left click to fire, R to restart, Escape to release the mouse.
The UI is currently Portuguese. Windows 10/11 and an OpenGL 3.3 capable GPU/driver are required.

## Build from source
Install CMake 3.18+, Ninja and MinGW-w64 (C++20), and put their `bin` directories on PATH.
CMake automatically expands the included `vendor.zip` into `vendor/`; no account, API key or network service is required for local scenes.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
.\build\LiorEngine.exe examples/Setor07/setor07.json
.\build\LiorEngine.exe --play examples/Setor07/setor07.json
```

The build produces the editor; sample scenes and their sibling assets/scripts must remain together.
MSVC support is present in CMake but this portfolio build is verified with MinGW-w64 only.

## Features and limits
Scene hierarchy, transform/material inspector, JSON scene save/load, imported meshes, in-editor play, Lua callbacks and bounding-volume raycasts.
This is a prototype, not a production replacement for an established engine. Skeletal animation, a UI editor, full rigid-body physics and cross-platform export are not implemented.
Optional AI scene generation is a separate feature requiring an explicitly configured endpoint; it is not needed to run the examples. Never commit API keys or editor settings.

See [architecture](docs/ARCHITECTURE.md), [third-party notices](THIRD_PARTY_NOTICES.md) and the tests. No license is granted for the author's code unless separately agreed; third-party components retain their own licenses.

## Short preview
[Watch the editor preview](media/lior-editor-preview.mp4?raw=true). A 37-second cut from an actual screen recording: entity creation and inspection, followed by in-editor play mode and movement. English identification caption; original Portuguese UI. Audio is omitted.
