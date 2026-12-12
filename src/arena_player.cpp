#include "arena_player.h"

#include <algorithm>
#include <imgui.h>

#include "script.h"

namespace lior {

void ArenaPlayer::syncCamera(const Entity& entity) {
    camera.pos = entity.pos;
    camera.yaw = radians(entity.rot.y);
    camera.pitch = radians(entity.rot.x);
    camera.fovDeg = entity.fov;
}

void ArenaPlayer::init() {
    for (int i = 0; i < static_cast<int>(scene.entities.size()); ++i) {
        const Entity& entity = scene.entities[i];
        if (entity.collectible) ++totalCollect;
        if (gameCamera < 0 && entity.type == EntityType::Camera && entity.isGameCamera) {
            gameCamera = i;
            syncCamera(entity);
        }
    }
}

void ArenaPlayer::update(const Window& window, float dt) {
    const bool focused = GetForegroundWindow() == window.hwnd && !IsIconic(window.hwnd);
    const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool wasCaptured = captured;
    if (!focused || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        captured = false;
    } else if (clicked) {
        captured = true;
    }

    if (captured) {
        POINT center{window.width / 2, window.height / 2};
        POINT cursor{};
        const bool positioned = ClientToScreen(window.hwnd, &center) && GetCursorPos(&cursor);
        const float dx = wasCaptured && positioned ? float(cursor.x - center.x) : 0.0f;
        const float dy = wasCaptured && positioned ? float(cursor.y - center.y) : 0.0f;
        if (positioned) SetCursorPos(center.x, center.y);
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        script::setPointerInput(dx, dy, wasCaptured && clicked);
        scene.updatePlay(dt);
        script::update(scene, dt);
        if (gameCamera >= 0 && !scene.entities[gameCamera].freeCam) {
            syncCamera(scene.entities[gameCamera]);
        } else {
            camera.look(dx, dy);
            Vec3 movement{
                float(ImGui::IsKeyDown(ImGuiKey_D)) - float(ImGui::IsKeyDown(ImGuiKey_A)),
                float(ImGui::IsKeyDown(ImGuiKey_E)) - float(ImGui::IsKeyDown(ImGuiKey_Q)),
                float(ImGui::IsKeyDown(ImGuiKey_W)) - float(ImGui::IsKeyDown(ImGuiKey_S))};
            if (length(movement) > 0.01f)
                camera.move(normalize(movement), dt, ImGui::GetIO().KeyShift ? 3.0f : 1.0f);
        }
        for (int i = static_cast<int>(scene.entities.size()) - 1; i >= 0; --i) {
            const Entity& entity = scene.entities[i];
            if (entity.type != EntityType::Camera && entity.collectible &&
                    length(entity.pos - camera.pos) < 1.6f) {
                scene.entities.erase(scene.entities.begin() + i);
                if (i < gameCamera) --gameCamera;
                ++collected;
            }
        }
    }
}

void ArenaPlayer::draw(unsigned long long texture) {
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    const ImVec2 origin = viewport.Pos;
    const ImVec2 size = viewport.Size;
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (texture != 0) draw->AddImage(texture, origin, end, ImVec2(0, 1), ImVec2(1, 0));

    const ImVec2 center(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    const ImU32 ink = IM_COL32(230, 249, 249, 255);
    const ImU32 accent = IM_COL32(123, 234, 214, 255);
    const ImU32 panel = IM_COL32(8, 21, 28, 230);
    draw->AddRectFilled(ImVec2(origin.x + 24, origin.y + 24),
                        ImVec2(origin.x + 318, origin.y + 98), panel, 7);
    draw->AddText(ImVec2(origin.x + 40, origin.y + 37), accent, title.c_str());
    std::string status = script::hudText();
    if (status.empty() && totalCollect)
        status = "Itens " + std::to_string(collected) + "/" + std::to_string(totalCollect);
    draw->AddText(ImVec2(origin.x + 40, origin.y + 66), ink, status.c_str());

    if (captured) {
        const float flash = script::shotFlash();
        const ImU32 reticle = flash > 0.09f ? accent
                             : flash > 0 ? IM_COL32(255, 173, 104, 255) : ink;
        draw->AddCircle(center, flash > 0 ? 10.0f : 7.0f, IM_COL32(6, 13, 19, 240), 0, 4);
        draw->AddCircle(center, flash > 0 ? 10.0f : 7.0f, reticle, 0, 2);
        draw->AddCircleFilled(center, 1.5f, reticle);
    } else {
        draw->AddRectFilled(origin, end, IM_COL32(3, 12, 19, 155));
        draw->AddRectFilled(ImVec2(center.x - 195, center.y - 58),
                            ImVec2(center.x + 195, center.y + 58), panel, 9);
        const char* lines[] = {"Clique para jogar", "Mouse capturado durante a partida",
                               "Esc: pausar e liberar o mouse"};
        for (int i = 0; i < 3; ++i) {
            const ImVec2 text = ImGui::CalcTextSize(lines[i]);
            draw->AddText(ImVec2(center.x - text.x * 0.5f, center.y - 42 + i * 31),
                          i == 0 ? accent : ink, lines[i]);
        }
    }
}

} // namespace lior
