#include "editor.h"

#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>

#include <nlohmann/json.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <shellapi.h>

#include "assets.h"
#include "log.h"
#include "mesh_import.h"
#include "scene_document.h"
#include "script.h"
#include "window.h"

namespace lior {

static const char* kSceneSystemPrompt =
    "Voce e o criador de niveis interno da Lior Engine. Responda SOMENTE com JSON valido, sem "
    "texto antes ou depois, neste formato:\n"
    "{\"entities\":[{\"type\":\"cube\",\"name\":\"Cubo\",\"position\":[0,1,0],\"rotation\":[0,0,0],"
    "\"scale\":[1,1,1],\"color\":[1,1,1,1],\"spin\":false,\"spinSpeed\":60}]}\n"
    "Regras: type = \"cube\" ou \"plane\"; position/rotation/scale = 3 numeros; rotation em graus; "
    "color = 4 numeros entre 0 e 1 (alpha 1); no maximo 30 entidades; unidades em metros; chao em "
    "y=0 (um cubo de escala 1 sentado no chao fica em position.y = 1; um plano de escala 1 fica em "
    "y=0). Use cores variadas e distribua o espaco com bom senso estetico.";

static const char* kChatSystemPrompt =
    "Voce e o assistente de desenvolvimento da Lior Engine, um motor de jogos 3D em C++ com editor "
    "e OpenGL. Responda em portugues do Brasil, de forma curta e objetiva. Se o pedido for criado "
    "cenas/objetos 3D, troque para o modo 'Gerar cena (JSON)' e use o formato JSON da engine.";

static void aimAt(Camera& cam, Vec3 target) {
    Vec3 dir = normalize(target - cam.pos);
    cam.yaw = std::atan2(dir.z, dir.x);
    cam.pitch = std::asin(clampf(dir.y, -1.0f, 1.0f));
}

// ------------------------------------------------- raycast do viewport/gizmo

struct Ray {
    Vec3 o, d;
};

// Raio do mouse (coordenadas relativas a imagem do viewport) atraves da camera
static Ray screenRay(const Camera& cam, Vec2 mouse, int w, int h) {
    Ray r;
    r.o = cam.pos;
    float aspect = (h > 0) ? static_cast<float>(w) / static_cast<float>(h) : 1.0f;
    float ndcX = (mouse.x / static_cast<float>(w)) * 2.0f - 1.0f;
    float ndcY = 1.0f - (mouse.y / static_cast<float>(h)) * 2.0f;
    float tanF = std::tan(radians(cam.fovDeg) * 0.5f);
    Vec3 f = cam.forward();
    Vec3 rt = cam.right();
    Vec3 up = cross(rt, f);
    r.d = normalize(f + rt * (ndcX * tanF * aspect) + up * (ndcY * tanF));
    return r;
}

// Distancia entre o raio e o segmento [p, p+dir*len]; devolve t no raio e a distancia
static void raySegment(const Ray& ray, Vec3 p, Vec3 dir, float len, float& tOut,
                       float& distOut) {
    Vec3 seg = dir * len;
    Vec3 w0 = ray.o - p;
    float b = dot(ray.d, seg);
    float c = dot(seg, seg);
    float d = dot(ray.d, w0);
    float e = dot(seg, w0);
    float den = c - b * b; // dot(ray.d, ray.d) = 1
    float tSeg = (std::fabs(den) < 1e-8f) ? 0.0f : (e - b * d) / den;
    if (tSeg < 0.0f) tSeg = 0.0f;
    if (tSeg > 1.0f) tSeg = 1.0f;
    Vec3 pl = p + seg * tSeg;
    float tRay = dot(pl - ray.o, ray.d);
    if (tRay < 0.0f) tRay = 0.0f;
    distOut = length(ray.o + ray.d * tRay - pl);
    tOut = tRay;
}

static bool rayPlane(const Ray& ray, Vec3 po, Vec3 pn, float& tOut) {
    float den = dot(ray.d, pn);
    if (std::fabs(den) < 1e-6f) return false;
    tOut = dot(po - ray.o, pn) / den;
    return tOut >= 0.0f;
}

static bool rayAABB(const Ray& ray, Vec3 mn, Vec3 mx, float& tOut) {
    float tmin = -1e30f, tmax = 1e30f;
    const float* ro = &ray.o.x;
    const float* rd = &ray.d.x;
    const float* lo = &mn.x;
    const float* hi = &mx.x;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(rd[i]) < 1e-9f) {
            if (ro[i] < lo[i] || ro[i] > hi[i]) return false;
        } else {
            float t1 = (lo[i] - ro[i]) / rd[i];
            float t2 = (hi[i] - ro[i]) / rd[i];
            if (t1 > t2) {
                float tmp = t1;
                t1 = t2;
                t2 = tmp;
            }
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return false;
        }
    }
    if (tmax < 0.0f) return false;
    tOut = (tmin >= 0.0f) ? tmin : tmax;
    return true;
}

static Vec3 xformPoint(const Mat4& m, Vec3 p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

// AABB no mundo da entidade (clique/selecao no viewport)
static void entityBounds(const Entity& e, Vec3& mn, Vec3& mx) {
    Vec3 lo, hi;
    if (e.type == EntityType::Camera) {
        lo = {-0.22f, -0.22f, -0.22f};
        hi = {0.22f, 0.22f, 0.22f};
    } else if (e.type == EntityType::Plane) {
        lo = {-0.5f, -0.02f, -0.5f};
        hi = {0.5f, 0.02f, 0.5f};
    } else if (e.type == EntityType::Mesh && e.meshId >= 0 &&
               e.meshId < static_cast<int>(meshAssets().size())) {
        const MeshAsset& a = meshAssets()[e.meshId];
        lo = a.bmin;
        hi = a.bmax;
    } else {
        lo = {-1.0f, -1.0f, -1.0f};
        hi = {1.0f, 1.0f, 1.0f};
    }
    Mat4 m = composeTransform(e.pos, e.rot, e.scl);
    mn = {1e30f, 1e30f, 1e30f};
    mx = {-1e30f, -1e30f, -1e30f};
    for (int c = 0; c < 8; ++c) {
        Vec3 p{(c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z};
        Vec3 w = xformPoint(m, p);
        if (w.x < mn.x) mn.x = w.x;
        if (w.y < mn.y) mn.y = w.y;
        if (w.z < mn.z) mn.z = w.z;
        if (w.x > mx.x) mx.x = w.x;
        if (w.y > mx.y) mx.y = w.y;
        if (w.z > mx.z) mx.z = w.z;
    }
}

// Qual alvo do gizmo o raio atinge: 0..2 = eixo, -2 = centro, -1 = nada
static int pickGizmo(const Entity& e, int mode, const Ray& ray, float gs) {
    float tol = gs * 0.24f;
    float bestT = 1e30f;
    int best = -1;
    for (int axis = 0; axis < 3; ++axis) {
        Vec3 d = axisDir(axis);
        if (mode == 1) { // rotacionar: anel do eixo
            float t;
            if (rayPlane(ray, e.pos, d, t)) {
                Vec3 p = ray.o + ray.d * t;
                if (std::fabs(length(p - e.pos) - gs) < tol && t < bestT) {
                    bestT = t;
                    best = axis;
                }
            }
            continue;
        }
        float t = 0, dist = 0;
        raySegment(ray, e.pos, d, gs * 1.15f, t, dist);
        if (dist < tol && t < bestT) {
            bestT = t;
            best = axis;
        }
        Vec3 tip = e.pos + d * (gs * 1.05f);
        float tt = dot(tip - ray.o, ray.d);
        if (tt < 0) tt = 0;
        if (length(ray.o + ray.d * tt - tip) < tol * 1.3f && tt < bestT) {
            bestT = tt;
            best = axis;
        }
    }
    if (mode == 2) { // escalar: centro
        float t = dot(e.pos - ray.o, ray.d);
        if (t < 0) t = 0;
        if (length(ray.o + ray.d * t - e.pos) < tol * 1.4f && t < bestT) best = -2;
    }
    return best;
}

// Entidade mais proxima sob o raio (-1 = nenhuma)
static int pickEntity(const Scene& scene, const Ray& ray) {
    int best = -1;
    float bestT = 1e30f;
    for (int i = 0; i < static_cast<int>(scene.entities.size()); ++i) {
        Vec3 mn, mx;
        entityBounds(scene.entities[i], mn, mx);
        float t;
        if (rayAABB(ray, mn, mx, t) && t < bestT) {
            bestT = t;
            best = i;
        }
    }
    return best;
}

void Editor::init() {
    settingsLoad();
    // Importa todos os modelos Blender (.obj/.gltf/.glb) da pasta assets/
    loadMeshAssetsFromDir(exeDirectory() + "\\assets");
    scene.resetDefault();
    // demonstracao: anexa o script de exemplo ao logo, se ele existir
    if (GetFileAttributesA((script::scriptsDirectory() + "\\exemplo.lua").c_str()) !=
        INVALID_FILE_ATTRIBUTES) {
        for (auto& e : scene.entities)
            if (e.name == "Logo Blender") {
                e.script = "exemplo.lua";
                break;
            }
    }
    editorCam.pos = {4.5f, 3.2f, 6.5f};
    aimAt(editorCam, Vec3{0.0f, 1.0f, 0.0f});
    gameCam.pos = {0.0f, 1.6f, 6.0f};
    aimAt(gameCam, Vec3{0.0f, 1.0f, 0.0f});
    savedScene = scene.toJson();
    log::infof("Editor iniciado — WASD/QE + botao direito no Viewport");
    log::infof("IA: URL padrao %s (modelo %s)", ai.baseUrl.c_str(), ai.model.c_str());
}

void Editor::shutdown() { settingsSave(); }

namespace {

std::filesystem::path sceneDialog(HWND owner, bool saving, const std::filesystem::path& current) {
    std::array<wchar_t, 32768> buffer{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrFilter = L"Cenas Lior (*.json)\0*.json\0Todos os arquivos\0*.*\0";
    dialog.lpstrDefExt = L"json";
    const auto folder = current.parent_path();
    dialog.lpstrInitialDir = folder.empty() ? nullptr : folder.c_str();
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                   (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (saving ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))
        return std::filesystem::path(buffer.data());
    return {};
}

}

void Editor::attachWindow(void* handle) {
    windowHandle = handle;
    updateTitle();
}

void Editor::updateTitle() {
    const auto name = scenePath.empty() ? L"Cena sem nome" : scenePath.filename().wstring();
    const std::wstring title = L"Lior Engine 0.5 | " + name;
    SetWindowTextW(static_cast<HWND>(windowHandle), title.c_str());
}

void Editor::useSceneFolder(const std::filesystem::path& path) {
    const auto folder = path.empty() ? std::string{} : path.parent_path().string();
    setContentDirectory(folder);
    scriptSelected.clear();
    scriptText.clear();
    scriptDirty = false;
    assetsScanned = false;
    clearMeshAssets();
    loadMeshAssetsFromDir(contentDirectory() + "\\assets");
    for (auto& entity : scene.entities)
        if (entity.type == EntityType::Mesh) entity.meshId = meshAssetByName(entity.meshName);
}

bool Editor::openScene(const std::filesystem::path& path) {
    Scene loaded;
    std::string json, error;
    if (!readSceneFile(path, json, error) || !loaded.fromJson(json, &error)) {
        MessageBoxA(static_cast<HWND>(windowHandle), error.c_str(), "Abrir cena", MB_ICONERROR);
        return false;
    }
    scene = std::move(loaded);
    scenePath = std::filesystem::absolute(path);
    useSceneFolder(scenePath);
    savedScene = scene.toJson();
    gizmoDrag = false;
    updateTitle();
    return true;
}

bool Editor::saveScene(bool choosePath) {
    auto path = scenePath;
    if (choosePath || path.empty()) path = sceneDialog(static_cast<HWND>(windowHandle), true, scenePath);
    if (path.empty()) return false;
    path = std::filesystem::absolute(path);

    const auto oldFolder = std::filesystem::path(contentDirectory());
    std::error_code ec;
    const bool sameFolder = std::filesystem::equivalent(oldFolder, path.parent_path(), ec);
    if (!sameFolder) {
        if (scriptDirty) {
            MessageBoxA(static_cast<HWND>(windowHandle),
                        "Salve o script aberto antes de mudar a pasta da cena.",
                        "Salvar cena", MB_ICONWARNING);
            return false;
        }
        for (const auto& entity : scene.entities) {
            const bool meshMissing = entity.type == EntityType::Mesh &&
                !std::filesystem::is_regular_file(path.parent_path() / "assets" / entity.meshName, ec);
            const bool scriptMissing = !entity.script.empty() &&
                !std::filesystem::is_regular_file(path.parent_path() / "scripts" / entity.script, ec);
            if (meshMissing || scriptMissing) {
                MessageBoxA(static_cast<HWND>(windowHandle),
                    "Copie as pastas assets e scripts do projeto para a pasta de destino antes de salvar.",
                    "Salvar cena", MB_ICONWARNING);
                return false;
            }
        }
    }

    const std::string json = scene.toJson();
    std::string error;
    if (!writeSceneFile(path, json, error)) {
        MessageBoxA(static_cast<HWND>(windowHandle), error.c_str(), "Salvar cena", MB_ICONERROR);
        return false;
    }
    if (!sameFolder) useSceneFolder(path);
    scenePath = path;
    savedScene = json;
    updateTitle();
    log::infof("Cena salva: %s", path.filename().string().c_str());
    return true;
}

bool Editor::confirmDiscard() {
    if (scriptDirty) {
        int answer = MessageBoxW(static_cast<HWND>(windowHandle),
            L"Salvar o script antes de continuar?", L"Lior Engine", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDCANCEL) return false;
        if (answer == IDYES) {
            std::string error;
            if (!script::writeScript(scriptSelected, scriptText, &error)) {
                MessageBoxA(static_cast<HWND>(windowHandle), error.c_str(), "Salvar script", MB_ICONERROR);
                return false;
            }
            scriptDirty = false;
        }
    }
    if ((playing ? playSnapshot : scene).toJson() == savedScene) return true;
    int answer = MessageBoxW(static_cast<HWND>(windowHandle),
        L"Salvar as alterações na cena antes de continuar?", L"Lior Engine",
        MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDYES) {
        if (playing) stop();
        return saveScene(false);
    }
    return answer == IDNO;
}

bool Editor::confirmClose() { return confirmDiscard(); }

void Editor::chooseScene() {
    const auto path = sceneDialog(static_cast<HWND>(windowHandle), false, scenePath);
    if (!path.empty() && confirmDiscard()) openScene(path);
}

void Editor::newScene() {
    if (!confirmDiscard()) return;
    scene = Scene{};
    scenePath.clear();
    useSceneFolder({});
    savedScene = scene.toJson();
    gizmoDrag = false;
    updateTitle();
}

void Editor::previewScene() {
    if (scriptDirty || scenePath.empty() || scene.toJson() != savedScene) {
        if (MessageBoxW(static_cast<HWND>(windowHandle),
                L"Salvar a cena e os scripts para jogar em outra janela?",
                L"Lior Engine", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        if (scriptDirty) {
            std::string error;
            if (!script::writeScript(scriptSelected, scriptText, &error)) {
                MessageBoxA(static_cast<HWND>(windowHandle), error.c_str(), "Salvar script", MB_ICONERROR);
                return;
            }
            scriptDirty = false;
        }
        if (!saveScene(false)) return;
    }
    wchar_t executable[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, executable, MAX_PATH)) return;
    const std::wstring arguments = L"--play \"" + scenePath.wstring() + L"\"";
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(static_cast<HWND>(windowHandle), L"open",
            executable, arguments.c_str(), nullptr, SW_SHOWNORMAL)) <= 32) {
        MessageBoxW(static_cast<HWND>(windowHandle), L"Não foi possível abrir a janela de jogo.",
                    L"Lior Engine", MB_ICONERROR);
    }
}

// Camera do jogo: primeira entidade Camera marcada como "camera do jogo"
static int findGameCamera(const Scene& scene) {
    for (int i = 0; i < static_cast<int>(scene.entities.size()); ++i) {
        const Entity& c = scene.entities[i];
        if (c.type == EntityType::Camera && c.isGameCamera) return i;
    }
    return -1;
}

void Editor::play() {
    if (playing) return;
    playSnapshot = scene;
    savedEditorCam = editorCam;
    playing = true;
    score = 0;
    won = false;
    totalCollect = 0;
    for (const auto& e : scene.entities)
        if (e.collectible) ++totalCollect;

    // camera do jogo (se houver) senao comeco padrao com WASD livre
    int camIdx = findGameCamera(scene);
    if (camIdx >= 0) {
        const Entity& c = scene.entities[camIdx];
        gameCam.pos = c.pos;
        gameCam.yaw = radians(c.rot.y);
        gameCam.pitch = radians(c.rot.x);
        gameCam.fovDeg = c.fov;
        log::infof("Play — camera '%s'%s | %d coletaveis", c.name.c_str(),
                   c.freeCam ? " (livre: WASD)" : " (fixa)", totalCollect);
    } else {
        gameCam.pos = {0.0f, 1.6f, 6.0f};
        gameCam.fovDeg = 60.0f;
        aimAt(gameCam, Vec3{0.0f, 1.0f, 0.0f});
        log::infof("Play — sem camera do jogo (WASD livre) | %d coletaveis", totalCollect);
    }

    // scripts das entidades
    std::string serr;
    if (!script::start(scene, &serr)) log::errorf("Scripts: %s", serr.c_str());
}

void Editor::stop() {
    if (!playing) return;
    script::stop(scene); // onStop roda antes de restaurar a cena
    scene = std::move(playSnapshot);
    editorCam = savedEditorCam;
    playing = false;
    score = 0;
    totalCollect = 0;
    won = false;
    log::infof("Stop — cena restaurada");
}

// --- atualização por frame (antes do ImGui) ---

void Editor::update(float dt) {
    ImGuiIO& io = ImGui::GetIO();
    if (dt > 0.0f) fps = fps * 0.9f + (1.0f / dt) * 0.1f;

    // F5 alterna Jogar/Parar (padrao das engines)
    if (ImGui::Shortcut(ImGuiKey_F5, ImGuiInputFlags_RouteGlobal)) {
        if (playing)
            stop();
        else
            play();
    }

    if (playing) {
        scene.updatePlay(dt);
        const bool pointerLook = imageHovered && io.MouseDown[1];
        script::setPointerInput(pointerLook ? io.MouseDelta.x : 0.0f,
                                pointerLook ? io.MouseDelta.y : 0.0f,
                                imageHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left));
        script::update(scene, dt); // onUpdate das entidades com script

        // camera do jogo: segue a entidade camera marcada (a menos que livre)
        int camIdx = findGameCamera(scene);
        bool camFree = true;
        if (camIdx >= 0) {
            const Entity& c = scene.entities[camIdx];
            camFree = c.freeCam;
            if (!camFree) {
                gameCam.pos = c.pos;
                gameCam.yaw = radians(c.rot.y);
                gameCam.pitch = radians(c.rot.x);
                gameCam.fovDeg = c.fov;
            }
        }

        // coleta de itens proximos a camera do jogo
        for (int i = static_cast<int>(scene.entities.size()) - 1; i >= 0; --i) {
            const Entity& e = scene.entities[i];
            if (!e.collectible) continue;
            if (length(e.pos - gameCam.pos) < 1.6f) {
                ++score;
                log::infof("Coletado: %s (%d/%d)", e.name.c_str(), score, totalCollect);
                scene.entities.erase(scene.entities.begin() + i);
                if (scene.selected == i)
                    scene.selected = -1;
                else if (scene.selected > i)
                    --scene.selected;
                if (!won && totalCollect > 0 && score >= totalCollect) {
                    won = true;
                    log::infof("PARABENS! Todas as %d caixas coletadas!", totalCollect);
                }
            }
        }

        if (camFree) {
            if (viewportHovered && io.MouseDown[1]) gameCam.look(io.MouseDelta.x, io.MouseDelta.y);
            if (!io.WantCaptureKeyboard) {
                Vec3 l{0, 0, 0};
                if (ImGui::IsKeyDown(ImGuiKey_W)) l.z += 1;
                if (ImGui::IsKeyDown(ImGuiKey_S)) l.z -= 1;
                if (ImGui::IsKeyDown(ImGuiKey_D)) l.x += 1;
                if (ImGui::IsKeyDown(ImGuiKey_A)) l.x -= 1;
                if (ImGui::IsKeyDown(ImGuiKey_E)) l.y += 1;
                if (ImGui::IsKeyDown(ImGuiKey_Q)) l.y -= 1;
                if (length(l) > 0.01f)
                    gameCam.move(normalize(l), dt, io.KeyShift ? 3.0f : 1.0f);
            }
        }
    } else {
        // --- modo editor: gizmo de transformacao + camera livre ---
        gizmoInput();
        if (viewportHovered && !gizmoDrag && io.MouseDown[1])
            editorCam.look(io.MouseDelta.x, io.MouseDelta.y);
        if (!gizmoDrag && !io.WantCaptureKeyboard) {
            Vec3 l{0, 0, 0};
            if (ImGui::IsKeyDown(ImGuiKey_W)) l.z += 1;
            if (ImGui::IsKeyDown(ImGuiKey_S)) l.z -= 1;
            if (ImGui::IsKeyDown(ImGuiKey_D)) l.x += 1;
            if (ImGui::IsKeyDown(ImGuiKey_A)) l.x -= 1;
            if (ImGui::IsKeyDown(ImGuiKey_E)) l.y += 1;
            if (ImGui::IsKeyDown(ImGuiKey_Q)) l.y -= 1;
            if (length(l) > 0.01f) editorCam.move(normalize(l), dt, io.KeyShift ? 3.0f : 1.0f);
        }
    }
}

// ------------------------------------------------- gizmo (viewport)

float Editor::gizmoSize(const Vec3& pos) const {
    float g = length(editorCam.pos - pos) * 0.11f;
    return g < 0.02f ? 0.02f : g;
}

void Editor::beginBodyDrag(const Vec3& hitPoint) {
    if (scene.selected < 0 || scene.selected >= static_cast<int>(scene.entities.size())) return;
    gizmoDrag = true;
    dragAxis = -1; // -1 = arrasto do corpo
    dragStartPos = scene.entities[scene.selected].pos;
    dragPlaneO = hitPoint;
    dragPlaneN = normalize(editorCam.pos - hitPoint);
    if (length(dragPlaneN) < 1e-5f) dragPlaneN = {0, 1, 0};
}

void Editor::gizmoInput() {
    ImGuiIO& io = ImGui::GetIO();

    // arrasto em andamento: continua ate soltar o botao
    if (gizmoDrag) {
        if (!io.MouseDown[0]) {
            gizmoDrag = false;
            dragAxis = -1;
        } else {
            gizmoDragApply();
            return;
        }
    }

    // atalhos de modo: G mover, R rotacionar, T escalar
    if (!io.WantCaptureKeyboard) {
        if (ImGui::IsKeyPressed(ImGuiKey_G, false)) gizmoMode = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) gizmoMode = 1;
        if (ImGui::IsKeyPressed(ImGuiKey_T, false)) gizmoMode = 2;
    }

    bool overImage = imageHovered && !gizmoUIHovered;
    if (!overImage || viewportW <= 0 || viewportH <= 0) {
        gizmoHot = -1;
        return;
    }
    if (scene.selected < 0 || scene.selected >= static_cast<int>(scene.entities.size())) {
        gizmoHot = -1;
        return;
    }

    Vec2 m{io.MousePos.x, io.MousePos.y};
    Vec2 rel{m.x - viewportImageMin.x, m.y - viewportImageMin.y};
    if (rel.x < 0 || rel.y < 0 || rel.x >= viewportW || rel.y >= viewportH) {
        gizmoHot = -1;
        return;
    }
    Ray ray = screenRay(editorCam, rel, viewportW, viewportH);
    Entity& e = scene.entities[scene.selected];
    float gs = gizmoSize(e.pos);
    int hot = pickGizmo(e, gizmoMode, ray, gs);
    gizmoHot = hot;

    if (!io.MouseClicked[0]) return;

    if (hot != -1) {
        // comeca a arrastar o alvo do gizmo
        gizmoDrag = true;
        dragAxis = hot;
        dragStartPos = e.pos;
        dragStartScale = e.scl;
        dragStartRot = e.rot;
        if (gizmoMode == 1 && hot >= 0) {
            dragPlaneO = e.pos;
            dragPlaneN = axisDir(hot);
            float t;
            if (rayPlane(ray, dragPlaneO, dragPlaneN, t)) {
                Vec3 p = ray.o + ray.d * t;
                Vec3 u, v;
                axisBasis(hot, u, v);
                dragStartAngle = std::atan2(dot(p - e.pos, v), dot(p - e.pos, u));
            } else {
                dragStartAngle = 0.0f;
            }
        } else if (hot >= 0) {
            // plano que contem o eixo e encara a camera
            Vec3 a = axisDir(hot);
            Vec3 toCam = normalize(editorCam.pos - e.pos);
            Vec3 n = toCam - a * dot(toCam, a);
            if (length(n) < 1e-4f) n = Vec3{0, 1, 0} - a * a.y;
            dragPlaneO = e.pos;
            dragPlaneN = normalize(n);
            dragMouseStart = m;
        } else {
            dragMouseStart = m; // centro: escala uniforme
        }
        return;
    }

    // clique fora do gizmo: seleciona a entidade sob o mouse (ou desmarca)
    int hit = pickEntity(scene, ray);
    if (hit != scene.selected) scene.selected = hit;
    if (hit >= 0) {
        Vec3 mn, mx;
        entityBounds(scene.entities[hit], mn, mx);
        float t;
        if (rayAABB(ray, mn, mx, t)) beginBodyDrag(ray.o + ray.d * t);
    }
}

void Editor::gizmoDragApply() {
    ImGuiIO& io = ImGui::GetIO();
    if (scene.selected < 0 || scene.selected >= static_cast<int>(scene.entities.size())) {
        gizmoDrag = false;
        return;
    }
    Entity& e = scene.entities[scene.selected];
    Vec2 m{io.MousePos.x, io.MousePos.y};
    Vec2 rel{m.x - viewportImageMin.x, m.y - viewportImageMin.y};
    Ray ray = screenRay(editorCam, rel, viewportW, viewportH);
    bool snap = io.KeyCtrl; // Ctrl = fixar na grade

    if (dragAxis == -2) {
        // escala uniforme pelo arrasto horizontal do mouse
        float dm = (m.x - dragMouseStart.x) + (m.y - dragMouseStart.y);
        float factor = 1.0f + dm * 0.006f;
        if (snap) factor = std::round(factor * 4.0f) / 4.0f;
        if (factor < 0.02f) factor = 0.02f;
        e.scl = {dragStartScale.x * factor, dragStartScale.y * factor,
                 dragStartScale.z * factor};
        return;
    }

    if (dragAxis == -1) {
        // corpo: arrasta no plano virado para a camera
        float t;
        if (rayPlane(ray, dragPlaneO, dragPlaneN, t)) {
            Vec3 delta = (ray.o + ray.d * t) - dragPlaneO;
            if (snap) {
                delta.x = std::round(delta.x);
                delta.y = std::round(delta.y);
                delta.z = std::round(delta.z);
            }
            e.pos = dragStartPos + delta;
        }
        return;
    }

    float gs = gizmoSize(dragStartPos);

    if (gizmoMode == 1) {
        // rotacionar ao redor do eixo
        float t;
        if (rayPlane(ray, dragPlaneO, dragPlaneN, t)) {
            Vec3 p = ray.o + ray.d * t;
            Vec3 u, v;
            axisBasis(dragAxis, u, v);
            float a = std::atan2(dot(p - dragStartPos, v), dot(p - dragStartPos, u));
            float delta = degrees(a - dragStartAngle);
            if (snap) delta = std::round(delta / 15.0f) * 15.0f;
            e.rot = dragStartRot;
            if (dragAxis == 0)
                e.rot.x += delta;
            else if (dragAxis == 1)
                e.rot.y += delta;
            else
                e.rot.z += delta;
        }
        return;
    }

    // mover/escalar ao longo do eixo
    float t;
    if (!rayPlane(ray, dragPlaneO, dragPlaneN, t)) return;
    float along = dot((ray.o + ray.d * t) - dragStartPos, axisDir(dragAxis));
    if (gizmoMode == 0) {
        if (snap) along = std::round(along);
        e.pos = dragStartPos + axisDir(dragAxis) * along;
    } else {
        float factor = 1.0f + along / gs;
        if (snap) factor = std::round(factor * 4.0f) / 4.0f;
        if (factor < 0.02f) factor = 0.02f;
        if (dragAxis == 0)
            e.scl.x = dragStartScale.x * factor;
        else if (dragAxis == 1)
            e.scl.y = dragStartScale.y * factor;
        else
            e.scl.z = dragStartScale.z * factor;
    }
}

// --- UI ---

void Editor::setupDock() {
    ImGuiViewport* vp = ImGui::GetMainViewport();

    // Janela-host fullscreen (mesmo padrao do demo "Advanced" do ImGui)
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;
    ImGui::Begin("##LiorDockHost", nullptr, hostFlags);
    ImGui::PopStyleVar(3);

    ImGuiID id = ImGui::GetID("LiorDock");

    if (!dockInitialized) {
        ImGui::DockBuilderRemoveNode(id);
        ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(id, vp->WorkSize);
        ImGuiID center = id;
        ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.16f, nullptr, &center);
        ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.23f, nullptr, &center);
        ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.34f, nullptr, &center);
        ImGui::DockBuilderDockWindow("Hierarquia", left);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Console", bottom);
        ImGui::DockBuilderDockWindow("IA (Criador)", bottom);
        ImGui::DockBuilderDockWindow("Assets", bottom);
        ImGui::DockBuilderDockWindow("Scripts", bottom);
        ImGui::DockBuilderDockWindow("Viewport", center);
        ImGui::DockBuilderFinish(id);
        dockInitialized = true;
    }

    // Importante: sempre submeter o DockSpace, mesmo que o Begin retorne false,
    // senao todas as janelas dockadas se desmembram.
    ImGui::DockSpace(id, ImVec2(0.0f, 0.0f));
    ImGui::End();
}

void Editor::draw() {
    setupDock();
    aiPoll();
    drawMenuBar();
    drawToolbar();
    drawViewport();
    drawHierarchy();
    drawInspector();
    drawConsole();
    drawScripts();
    drawAssets();
    drawAi();
    if (showAbout) drawAbout();
}

void Editor::drawMenuBar() {
    if (!playing) {
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_RouteGlobal)) chooseScene();
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S,
                            ImGuiInputFlags_RouteGlobal)) saveScene(true);
        else if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S,
                                 ImGuiInputFlags_RouteGlobal)) saveScene(false);
    }
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Arquivo")) {
        if (ImGui::MenuItem("Nova cena", nullptr, false, !playing)) newScene();
        if (ImGui::MenuItem("Abrir cena...", "Ctrl+O", false, !playing)) chooseScene();
        if (ImGui::MenuItem("Salvar cena", "Ctrl+S", false, !playing)) saveScene(false);
        if (ImGui::MenuItem("Salvar cena como...", "Ctrl+Shift+S", false, !playing)) saveScene(true);
        if (ImGui::MenuItem("Jogar em outra janela", nullptr, false, !playing)) previewScene();
        ImGui::Separator();
        if (ImGui::MenuItem("Sair")) PostMessageW(static_cast<HWND>(windowHandle), WM_CLOSE, 0, 0);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Exibir")) {
        ImGui::MenuItem("Grade", nullptr, &showGrid);
        ImGui::MenuItem("Estatisticas", nullptr, &showStats);
        bool ssaaOn = (ssaa == 2);
        if (ImGui::MenuItem("SSAA 2x (anti-serrilhado)", nullptr, &ssaaOn)) ssaa = ssaaOn ? 2 : 1;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Ajuda")) {
        if (ImGui::MenuItem("Sobre a Lior Engine")) showAbout = true;
        ImGui::EndMenu();
    }
    if (showStats) {
        char buf[48];
        snprintf(buf, sizeof(buf), "%.0f FPS", fps);
        ImGui::SameLine(ImGui::GetWindowWidth() - 70.0f);
        ImGui::TextDisabled("%s", buf);
    }
    ImGui::EndMainMenuBar();
}

void Editor::drawToolbar() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 size(260, 36);
    ImGui::SetNextWindowPos(
        ImVec2(vp->WorkPos.x + (vp->WorkSize.x - size.x) * 0.5f, vp->WorkPos.y));
    ImGui::SetNextWindowSize(size);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoDocking;
    if (ImGui::Begin("##Toolbar", nullptr, flags)) {
        if (playing) {
            if (ImGui::Button("Parar", ImVec2(72, 24))) stop();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.55f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.65f, 0.34f, 1.0f));
            if (ImGui::Button("Jogar", ImVec2(72, 24))) play();
            ImGui::PopStyleColor(2);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", playing ? "MODO JOGO" : "MODO EDITOR");
    }
    ImGui::End();
}

void Editor::drawViewport() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (ImGui::Begin("Viewport", nullptr, flags)) {
        ImVec2 avail = ImGui::GetContentRegionAvail();
        if (avail.x >= 64 && avail.y >= 64) {
            viewportW = static_cast<int>(avail.x);
            viewportH = static_cast<int>(avail.y);
        }
        viewportHovered = ImGui::IsWindowHovered();
        if (viewportTexture != 0 && viewportW > 0) {
            ImGui::Image(reinterpret_cast<ImTextureID>(viewportTexture), avail, ImVec2(0, 1),
                         ImVec2(1, 0));
        } else {
            ImGui::Dummy(avail);
        }
        // retangulo da imagem no tela (o gizmo usa no update do proximo frame)
        {
            ImVec2 imin = ImGui::GetItemRectMin();
            viewportImageMin = {imin.x, imin.y};
            ImGuiIO& io = ImGui::GetIO();
            float rx = io.MousePos.x - imin.x;
            float ry = io.MousePos.y - imin.y;
            imageHovered = rx >= 0 && ry >= 0 && rx < avail.x && ry < avail.y;
        }

        // barra de ferramentas do gizmo (por cima da imagem, canto superior esquerdo)
        gizmoUIHovered = false;
        if (!playing && viewportTexture != 0) {
            ImGui::SetCursorPos(ImVec2(10, 10));
            bool anyHover = false;
            auto modeBtn = [&](const char* label, int mode) {
                bool active = (gizmoMode == mode);
                if (active)
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.42f, 0.72f, 1.0f));
                if (ImGui::Button(label)) gizmoMode = mode;
                if (active) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) anyHover = true;
                ImGui::SameLine();
            };
            modeBtn("Mover (G)", 0);
            modeBtn("Girar (R)", 1);
            modeBtn("Escalar (T)", 2);
            gizmoUIHovered = anyHover;
        }

        if (playing && !script::hudText().empty()) {
            ImVec2 pos = ImGui::GetWindowPos();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddText(ImVec2(pos.x + 16, pos.y + 42),
                          IM_COL32(220, 250, 241, 255), script::hudText().c_str());
            if (viewportTexture != 0) {
                const ImVec2 center(viewportImageMin.x + viewportW * 0.5f,
                                    viewportImageMin.y + viewportH * 0.5f);
                draw->AddCircle(center, 7.0f, IM_COL32(220, 250, 241, 255), 0, 2);
            }
        }
        if (showStats) {
            char buf[352];
            if (playing && !script::hudText().empty()) {
                snprintf(buf, sizeof(buf), "Mouse direito: mirar | F5: parar");
            } else if (playing) {
                snprintf(buf, sizeof(buf),
                         "JOGO | Caixas: %d/%d | %d draw calls\n"
                         "WASD/QE + botao direito = jogar | Shift = acelerar | F5 = parar",
                         score, totalCollect, drawCalls);
            } else {
                snprintf(buf, sizeof(buf),
                         "EDITOR | %dx%d | %d draw calls | SSAA %dx\n"
                         "WASD/QE + dir. = camera | F5 = jogar\n"
                         "G mover | R girar | T escalar | Ctrl = fixar | clique = selecionar",
                         viewportW, viewportH, drawCalls, ssaa);
            }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 p = ImGui::GetWindowPos();
            ImVec2 wsz = ImGui::GetWindowSize();
            dl->AddText(ImVec2(p.x + 10, p.y + wsz.y - 54), IM_COL32(225, 230, 240, 255), buf);
            if (won) {
                dl->AddText(ImVec2(p.x + 10, p.y + wsz.y - 84), IM_COL32(120, 235, 140, 255),
                            "TODAS AS CAIXAS COLETADAS! Voce venceu!");
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void Editor::drawHierarchy() {
    if (!ImGui::Begin("Hierarquia")) {
        ImGui::End();
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5, 3));
    if (ImGui::Button("+ Cubo")) {
        Entity e;
        e.name = "Cubo";
        e.type = EntityType::Cube;
        e.pos = {0.0f, 1.0f, 0.0f};
        scene.add(std::move(e));
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Plano")) {
        Entity e;
        e.name = "Plano";
        e.type = EntityType::Plane;
        e.scl = {8, 1, 8};
        scene.add(std::move(e));
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Camera")) {
        Entity c;
        c.name = "Camera";
        c.type = EntityType::Camera;
        c.pos = editorCam.pos;
        c.rot = {degrees(editorCam.pitch), degrees(editorCam.yaw), 0};
        // a primeira camera da cena ja vira a camera do jogo
        c.isGameCamera = true;
        for (const auto& o : scene.entities)
            if (o.type == EntityType::Camera) c.isGameCamera = false;
        scene.add(std::move(c));
        log::infof("Camera criada na vista atual%s",
                   scene.entities.back().isGameCamera ? " (camera do jogo)" : "");
    }
    ImGui::PopStyleVar();
    ImGui::Separator();
    for (int i = 0; i < static_cast<int>(scene.entities.size()); ++i) {
        ImGui::PushID(i);
        bool sel = (scene.selected == i);
        const char* icon = (scene.entities[i].type == EntityType::Plane)     ? "[P] "
                           : scene.entities[i].type == EntityType::Mesh      ? "[M] "
                           : scene.entities[i].type == EntityType::Camera    ? "[Cam] "
                                                                            : "[C] ";
        std::string label = std::string(icon) + scene.entities[i].name;
        if (ImGui::Selectable(label.c_str(), sel)) scene.selected = i;
        ImGui::PopID();
    }
    if (scene.selected >= 0 && scene.selected < static_cast<int>(scene.entities.size())) {
        ImGui::Separator();
        if (ImGui::Button("Duplicar")) scene.duplicateSelected();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.45f, 0.45f, 1.0f));
        if (ImGui::Button("Excluir")) scene.removeSelected();
        ImGui::PopStyleColor();
    }
    ImGui::Separator();
    ImGui::TextDisabled("%d entidades", static_cast<int>(scene.entities.size()));
    ImGui::End();
}

void Editor::drawInspector() {
    if (!ImGui::Begin("Inspector")) {
        ImGui::End();
        return;
    }
    if (scene.selected < 0 || scene.selected >= static_cast<int>(scene.entities.size())) {
        ImGui::TextDisabled("Selecione uma entidade na Hierarquia\nou clique no Viewport.");
        ImGui::End();
        return;
    }
    Entity& e = scene.entities[scene.selected];
    ImGui::InputText("Nome", &e.name);
    int t = (e.type == EntityType::Plane)     ? 1
            : e.type == EntityType::Mesh      ? 2
            : e.type == EntityType::Camera    ? 3
                                              : 0;
    if (ImGui::Combo("Tipo", &t, "Cubo\0Plano\0Malha\0Camera\0")) {
        e.type = t == 1      ? EntityType::Plane
                 : t == 2    ? EntityType::Mesh
                 : t == 3    ? EntityType::Camera
                             : EntityType::Cube;
        if (e.type == EntityType::Mesh && e.meshId < 0 && !meshAssets().empty()) {
            e.meshId = 0;
            e.meshName = meshAssets()[0].name;
        }
    }
    if (e.type == EntityType::Mesh) {
        auto& assets = meshAssets();
        if (assets.empty()) {
            ImGui::TextDisabled("Nenhum modelo em assets/ (.obj/.glb/.gltf)");
        } else {
            int cur = (e.meshId >= 0 && e.meshId < static_cast<int>(assets.size())) ? e.meshId : 0;
            std::vector<const char*> names;
            for (const auto& a : assets) names.push_back(a.name.c_str());
            if (ImGui::Combo("Modelo", &cur, names.data(), static_cast<int>(names.size()))) {
                e.meshId = cur;
                e.meshName = assets[cur].name;
            }
            if (cur >= 0 && cur < static_cast<int>(assets.size()))
                ImGui::TextDisabled("%d triangulos", assets[cur].triangles);
        }
    }
    ImGui::DragFloat3("Posicao", &e.pos.x, 0.05f);
    ImGui::DragFloat3("Rotacao", &e.rot.x, 0.5f);

    if (e.type == EntityType::Camera) {
        ImGui::TextDisabled("X = olhar cima/baixo | Y = girar | Z = inclinar");
        ImGui::SliderFloat("FOV", &e.fov, 20.0f, 120.0f, "%.0f graus");
        ImGui::Separator();
        if (ImGui::Checkbox("Camera do jogo (usada no Play)", &e.isGameCamera)) {
            if (e.isGameCamera) // so uma camera do jogo por vez
                for (auto& o : scene.entities)
                    if (&o != &e && o.type == EntityType::Camera) o.isGameCamera = false;
        }
        if (e.isGameCamera) ImGui::Checkbox("Livre (WASD) no Play", &e.freeCam);
        if (ImGui::Button("Ver pela camera")) {
            editorCam.pos = e.pos;
            editorCam.yaw = radians(e.rot.y);
            editorCam.pitch = radians(e.rot.x);
            editorCam.fovDeg = e.fov;
        }
        ImGui::SameLine();
        if (ImGui::Button("Copiar vista do editor")) {
            e.pos = editorCam.pos;
            e.rot = {degrees(editorCam.pitch), degrees(editorCam.yaw), 0};
            e.fov = editorCam.fovDeg;
        }
    } else {
        ImGui::DragFloat3("Escala", &e.scl.x, 0.02f);
        ImGui::ColorEdit4("Cor", &e.color.x);
        ImGui::Separator();
        ImGui::Checkbox("Girar durante o Play", &e.spin);
        if (e.spin) ImGui::SliderFloat("Velocidade", &e.spinSpeed, -360.0f, 360.0f, "%.0f graus/s");
        ImGui::Checkbox("Coletavel (moeda)", &e.collectible);
    }

    // --- script da entidade (roda no Play) ---
    ImGui::Separator();
    ImGui::Text("Script");
    {
        auto files = script::listScripts();
        const char* preview = e.script.empty() ? "(nenhum)" : e.script.c_str();
        if (ImGui::BeginCombo("Arquivo", preview)) {
            if (ImGui::Selectable("(nenhum)", e.script.empty())) e.script.clear();
            for (const auto& f : files) {
                bool sel = (f == e.script);
                if (ImGui::Selectable(f.c_str(), sel)) e.script = f;
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("+ Novo script")) {
            std::string err;
            std::string made = script::newScript("meu_script", &err);
            for (int n = 2; made.empty() && n < 100; ++n) {
                char nm[32];
                snprintf(nm, sizeof(nm), "meu_script_%d", n);
                made = script::newScript(nm, &err);
            }
            if (!made.empty()) {
                e.script = made;
                scriptSelected = made;
                scriptText = script::readScript(made, nullptr);
                scriptDirty = false;
            } else {
                log::warnf("Novo script: %s", err.c_str());
            }
        }
        if (!e.script.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Abrir")) {
                std::string path = script::scriptsDirectory() + "\\" + e.script;
                ShellExecuteA(nullptr, "open", "notepad.exe", path.c_str(), nullptr,
                              SW_SHOWNORMAL);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("roda no Play");
        } else {
            ImGui::TextDisabled("Nenhum — atribua um .lua da pasta scripts/");
        }
    }
    ImGui::End();
}

void Editor::drawConsole() {
    if (!ImGui::Begin("Console")) {
        ImGui::End();
        return;
    }
    if (ImGui::Button("Limpar")) log::entries().clear();
    ImGui::SameLine();
    ImGui::TextDisabled("%d registros", static_cast<int>(log::entries().size()));
    ImGui::Separator();
    ImGui::BeginChild("##scroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
    for (const auto& entry : log::entries()) {
        ImVec4 col = (entry.level == 2)   ? ImVec4(0.95f, 0.42f, 0.42f, 1.0f)
                     : (entry.level == 1) ? ImVec4(0.95f, 0.80f, 0.35f, 1.0f)
                                          : ImVec4(0.72f, 0.76f, 0.86f, 1.0f);
        ImGui::TextColored(col, "%s", entry.text.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

void Editor::drawScripts() {
    if (!ImGui::Begin("Scripts")) {
        ImGui::End();
        return;
    }
    auto files = script::listScripts();

    // linha de criacao
    static char newName[64] = "";
    ImGui::SetNextItemWidth(170);
    ImGui::InputText("##nomenovo", newName, sizeof(newName));
    ImGui::SameLine();
    if (ImGui::Button("Criar")) {
        if (newName[0]) {
            std::string err;
            std::string made = script::newScript(newName, &err);
            if (!made.empty()) {
                newName[0] = '\0';
                if (scriptDirty && !scriptSelected.empty())
                    script::writeScript(scriptSelected, scriptText, nullptr);
                scriptSelected = made;
                scriptText = script::readScript(made, nullptr);
                scriptDirty = false;
            } else {
                log::warnf("Criar script: %s", err.c_str());
            }
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%d arquivo(s) em scripts/", static_cast<int>(files.size()));
    ImGui::Separator();

    // lista de arquivos
    ImGui::BeginChild("##lista", ImVec2(180, 0), true);
    if (files.empty()) ImGui::TextDisabled("nenhum ainda");
    for (const auto& f : files) {
        bool sel = (f == scriptSelected);
        if (ImGui::Selectable(f.c_str(), sel) && !sel) {
            if (scriptDirty && !scriptSelected.empty())
                script::writeScript(scriptSelected, scriptText, nullptr);
            scriptSelected = f;
            scriptText = script::readScript(f, nullptr);
            scriptDirty = false;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // editor de texto
    ImGui::BeginChild("##editor", ImVec2(0, 0), false);
    if (scriptSelected.empty()) {
        ImGui::TextDisabled(
            "Selecione um script da lista ou crie um novo.\n\n"
            "Os scripts rodam durante o Play:\n"
            "  onStart(e)       - uma vez ao iniciar\n"
            "  onUpdate(e, dt)  - a cada frame\n"
            "  onStop(e)        - ao parar\n\n"
            "Exemplo:\n"
            "function onUpdate(e, dt)\n"
            "    e.rot.y = e.rot.y + 90 * dt\n"
            "end\n\n"
            "API: e.pos.x/.y/.z, e.rot, e.scl, e.color, e.vars,\n"
            "print(), time(), find(\"Nome\"), input.down(\"w\"),\n"
            "input.pressed(\"space\")");
    } else {
        ImGui::TextDisabled("%s%s", scriptSelected.c_str(), scriptDirty ? "   *" : "");
        float h = ImGui::GetContentRegionAvail().y - 30.0f;
        if (h < 80.0f) h = 80.0f;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputTextMultiline("##code", &scriptText, ImVec2(-1, h),
                                      ImGuiInputTextFlags_AllowTabInput))
            scriptDirty = true;
        if (ImGui::Button("Salvar")) {
            std::string err;
            if (script::writeScript(scriptSelected, scriptText, &err)) {
                scriptDirty = false;
                log::infof("Script salvo: %s", scriptSelected.c_str());
            } else {
                log::warnf("%s", err.c_str());
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Recarregar")) {
            scriptText = script::readScript(scriptSelected, nullptr);
            scriptDirty = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Abrir no Bloco de Notas")) {
            std::string path = script::scriptsDirectory() + "\\" + scriptSelected;
            ShellExecuteA(nullptr, "open", "notepad.exe", path.c_str(), nullptr, SW_SHOWNORMAL);
        }
        ImGui::SameLine();
        if (ImGui::Button("Excluir")) ImGui::OpenPopup("Excluir script?");
        if (ImGui::BeginPopupModal("Excluir script?", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Excluir %s? Isso nao pode ser desfeito.", scriptSelected.c_str());
            ImGui::Separator();
            if (ImGui::Button("Sim, excluir")) {
                script::deleteScript(scriptSelected);
                log::infof("Script excluido: %s", scriptSelected.c_str());
                scriptSelected.clear();
                scriptText.clear();
                scriptDirty = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancelar")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void Editor::drawAssets() {
    if (!ImGui::Begin("Assets")) {
        ImGui::End();
        return;
    }
    const std::string dir = contentDirectory() + "\\assets";
    if (ImGui::Button("Atualizar lista")) assetsScanned = false;
    auto& files = assetFiles;
    if (!assetsScanned) {
        files.clear();
        if (GetFileAttributesA(dir.c_str()) == INVALID_FILE_ATTRIBUTES)
            CreateDirectoryA(dir.c_str(), nullptr);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    isModelFile(fd.cFileName))
                    files.push_back(fd.cFileName);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        std::sort(files.begin(), files.end());
        assetsScanned = true;
    }

    ImGui::TextDisabled("Modelos na pasta assets/ (clique para colocar na cena):");
    ImGui::Separator();
    if (files.empty()) {
        ImGui::TextWrapped(
            "Nenhum modelo ainda.\n\nCopie arquivos .glb / .gltf / .obj para:\n%s\n\n"
            "No Blender: File > Export > glTF 2.0 (.glb) e exporte para essa pasta.",
            dir.c_str());
    } else {
        for (const auto& f : files) {
            int id = meshAssetByName(f);
            ImGui::PushID(f.c_str());
            if (ImGui::Selectable(f.c_str(), id >= 0)) {
                std::string err;
                if (id < 0) id = loadMeshAsset(dir + "\\" + f, &err);
                if (id >= 0) {
                    Entity e;
                    e.type = EntityType::Mesh;
                    e.meshId = id;
                    e.meshName = f;
                    auto dot = f.find_last_of('.');
                    e.name = (dot == std::string::npos) ? f : f.substr(0, dot);
                    Vec3 p = editorCam.pos + editorCam.forward() * 5.0f;
                    if (p.y < 0.3f) p.y = 0.3f;
                    e.pos = p;
                    scene.add(std::move(e));
                    log::infof("Asset colocado na cena: %s", f.c_str());
                } else {
                    log::errorf("Falha ao importar %s: %s", f.c_str(), err.c_str());
                }
            }
            ImGui::PopID();
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Na memoria (%d):", static_cast<int>(meshAssets().size()));
    for (const auto& a : meshAssets())
        ImGui::TextDisabled("  %s — %d tri", a.name.c_str(), a.triangles);
    ImGui::End();
}

void Editor::drawAi() {
    if (!ImGui::Begin("IA (Criador)")) {
        ImGui::End();
        return;
    }
    if (ImGui::CollapsingHeader("Conexao", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::InputText("URL base", &ai.baseUrl);
        ImGui::InputText("Modelo", &ai.model);
        ImGui::InputText("Chave de API", &ai.apiKey, ImGuiInputTextFlags_Password);
        ImGui::TextDisabled("Ollama local: http://127.0.0.1:11434/v1 (sem chave)");
        ImGui::TextDisabled("OpenAI: https://api.openai.com/v1 | DeepSeek, Groq, OpenRouter...");
    }
    ImGui::Separator();
    const char* modes[] = {"Conversar", "Gerar cena (JSON)"};
    ImGui::Combo("Modo", &aiMode, modes, 2);
    ImGui::InputTextMultiline("##prompt", &aiPrompt, ImVec2(-1, 84),
                              ImGuiInputTextFlags_AllowTabInput);
    if (aiBusy) {
        ImGui::TextDisabled("Gerando... (a IA pode levar alguns segundos)");
    } else {
        if (ImGui::Button("Enviar")) aiSend();
        ImGui::SameLine();
        if (ImGui::Button("Anel de cubos (sem IA)")) generateRingLocal();
        ImGui::SameLine();
        if (ImGui::Button("Limpar resposta")) {
            aiOutput.clear();
            aiLastError.clear();
        }
    }
    ImGui::Separator();
    if (!aiLastError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.45f, 0.45f, 1.0f));
        ImGui::TextWrapped("%s", aiLastError.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::BeginChild("##resposta", ImVec2(0, 0), true);
    if (!aiOutput.empty()) {
        ImGui::TextWrapped("%s", aiOutput.c_str());
        ImGui::Separator();
        if (ImGui::Button("Copiar")) ImGui::SetClipboardText(aiOutput.c_str());
    } else {
        ImGui::TextDisabled(
            "Sem resposta ainda.\n\n1. Configure a conexao acima (Ollama e gratis e local).\n"
            "2. Escreva um pedido, ex.: 'crie um corredor com 6 cubos coloridos'.\n"
            "3. Use o modo 'Gerar cena (JSON)' para a IA criar a cena direto no editor.");
    }
    ImGui::EndChild();
    ImGui::End();
}

void Editor::drawAbout() {
    ImGui::SetNextWindowSize(ImVec2(500, 0), ImGuiCond_Appearing);
    if (ImGui::Begin("Sobre a Lior Engine", &showAbout)) {
        ImGui::Text("Lior Engine 0.5 — Editor");
        ImGui::Separator();
        ImGui::TextWrapped("Renderizador: OpenGL 3.3 (loader proprio) | UI: Dear ImGui | "
                           "Scripts: Lua 5.4 | Matemática: módulo próprio (math.h)");
        ImGui::TextWrapped("Bibliotecas vendored: Dear ImGui (MIT), nlohmann/json (MIT), Lua (MIT).");
        ImGui::Separator();
        ImGui::TextWrapped(
            "0.5: abrir e salvar cenas, jogar em outra janela e raycast Lua. "
            "Ferramentas de criacao: gizmo no viewport, cameras de jogo, "
            "painel de scripts Lua. Proximo: fisica, audio e exportacao de jogo.");
        ImGui::Separator();
        ImGui::TextWrapped(
            "Controles: WASD/QE + botao direito = camera; G/R/T = mover/girar/escalar; "
            "Ctrl = fixar na grade; F5 = jogar/parar; ESC fecha.");
    }
    ImGui::End();
}

// --- IA ---

void Editor::aiSend() {
    if (aiBusy) return;
    if (aiPrompt.empty()) {
        aiLastError = "Escreva um pedido antes de enviar.";
        return;
    }
    const char* sys = (aiMode == 1) ? kSceneSystemPrompt : kChatSystemPrompt;
    std::vector<std::pair<std::string, std::string>> msgs = {
        {"system", sys}, {"user", aiPrompt}};
    AiSettings copy = ai;
    aiBusy = true;
    aiLastError.clear();
    aiOutput = "";
    log::infof("IA: enviando para %s (%s)...", ai.baseUrl.c_str(), ai.model.c_str());
    aiFuture = std::async(std::launch::async, [copy, msgs]() -> std::string {
        std::string err;
        std::string r = aiChat(copy, msgs, &err);
        if (!r.empty()) return r;
        return std::string("ERRO: ") + err;
    });
}

void Editor::aiPoll() {
    if (!aiBusy || !aiFuture.valid()) return;
    if (aiFuture.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    std::string r = aiFuture.get();
    aiBusy = false;
    if (r.rfind("ERRO:", 0) == 0) {
        aiLastError = r;
        aiOutput = r;
        log::warnf("%s", r.c_str());
        return;
    }
    aiOutput = r;
    if (aiMode == 1) {
        std::string err;
        if (scene.fromJson(r, &err)) {
            aiOutput = "Cena criada!\n\n" + r;
            log::infof("IA criou a cena com %d entidades",
                       static_cast<int>(scene.entities.size()));
        } else {
            aiLastError = "A IA respondeu, mas o JSON da cena e invalido: " + err;
            log::warnf("JSON de cena invalido: %s", err.c_str());
        }
    } else {
        log::infof("IA respondeu (%d caracteres)", static_cast<int>(r.size()));
    }
}

void Editor::generateRingLocal() {
    const int n = 8;
    for (int i = 0; i < n; ++i) {
        float a = (static_cast<float>(i) / n) * 2.0f * PI;
        Entity e;
        char name[32];
        snprintf(name, sizeof(name), "Cubo %d", i + 1);
        e.name = name;
        e.type = EntityType::Cube;
        e.pos = {std::cos(a) * 3.0f, 1.0f, std::sin(a) * 3.0f};
        e.rot = {0, degrees(a), 0};
        e.color = {0.55f + 0.45f * std::sin(a),
                   0.55f + 0.45f * std::sin(a + 2.1f),
                   0.55f + 0.45f * std::sin(a + 4.2f), 1.0f};
        e.spin = true;
        e.spinSpeed = 90.0f;
        scene.add(std::move(e));
    }
    log::infof("Anel de 8 cubos criado (gerador local, sem IA)");
}

// --- preferências ---

void Editor::settingsLoad() {
    std::ifstream in(exeDirectory() + "\\editor_settings.json");
    if (!in.is_open()) return;
    try {
        nlohmann::json j;
        in >> j;
        ai.baseUrl = j.value("base_url", ai.baseUrl);
        ai.model = j.value("model", ai.model);
        ai.apiKey = j.value("api_key", ai.apiKey);
        ssaa = j.value("ssaa", ssaa);
        showGrid = j.value("show_grid", showGrid);
    } catch (...) {
        log::warnf("editor_settings.json invalido — usando padroes");
    }
}

void Editor::settingsSave() {
    try {
        nlohmann::json j;
        j["base_url"] = ai.baseUrl;
        j["model"] = ai.model;
        j["api_key"] = ai.apiKey;
        j["ssaa"] = ssaa;
        j["show_grid"] = showGrid;
        std::ofstream out(exeDirectory() + "\\editor_settings.json");
        out << j.dump(2);
    } catch (...) {
        log::warnf("Falha ao salvar editor_settings.json");
    }
}

} // namespace lior
