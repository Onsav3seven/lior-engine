# Architecture

```mermaid
flowchart LR
  Win32[Win32 window and input] --> Editor[Dear ImGui editor]
  Editor --> Scene[Scene / Entity model]
  Scene <--> JSON[JSON scene document]
  Scene --> Renderer[OpenGL renderer]
  Assets[glTF / OBJ asset loader] --> Renderer
  Lua[Lua script runtime] <--> Scene
  Input[Frame input] --> Lua
  Editor --> Player[Arena player / play mode]
  Player --> Scene
```

`main.cpp` owns the window, graphics context and frame lifecycle. `editor.cpp` edits scene data. `scene.cpp` serializes entities and performs raycasts. `scene_document.cpp` writes via a temporary file and replaces the destination. `script.cpp` exposes callbacks (`onStart`, `onUpdate`, `onStop`) and input/HUD helpers. `assets.cpp`, `mesh_import.cpp`, `mesh.cpp` and `renderer.cpp` implement the render pipeline. `ai_client.cpp` is an optional HTTP client, not part of the offline demo dependency path.

Scene save/load and raycasts need regression coverage because editor changes must survive round trips and gameplay needs stable hit selection. Graphics correctness still requires a visual check on an OpenGL-capable Windows machine.
