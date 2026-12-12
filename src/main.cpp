// Lior Engine 0.2 — Editor (Win32 + OpenGL 3.3 + Dear ImGui)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <shellapi.h>

#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_win32.h>
#include <imgui.h>

#include "assets.h"
#include "arena_player.h"
#include "editor.h"
#include "gl.h"
#include "log.h"
#include "renderer.h"
#include "scene_document.h"
#include "script.h"
#include "window.h"

using namespace lior;

static void loadFont(HWND hwnd) {
    ImGuiIO& io = ImGui::GetIO();
    float dpi = 96.0f;
    using GetDpiFn = UINT(WINAPI*)(HWND);
    if (auto getDpi = reinterpret_cast<GetDpiFn>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"))) {
        UINT d = getDpi(hwnd);
        if (d > 0) dpi = static_cast<float>(d);
    }
    char winDir[MAX_PATH] = {};
    GetWindowsDirectoryA(winDir, MAX_PATH);
    std::string fontPath = std::string(winDir) + "\\Fonts\\segoeui.ttf";
    float size = 16.0f * (dpi / 96.0f);
    if (!io.Fonts->AddFontFromFileTTF(fontPath.c_str(), size)) {
        log::warnf("Fonte %s nao encontrada — usando padrao", fontPath.c_str());
        io.Fonts->AddFontDefault();
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    std::filesystem::path launchScene;
    bool playScene = false;
    if (arguments) {
        playScene = count == 3 && std::wstring(arguments[1]) == L"--play";
        if (playScene) launchScene = arguments[2];
        else if (count == 2) launchScene = arguments[1];
        LocalFree(arguments);
    }
    if (!launchScene.empty()) launchScene = std::filesystem::absolute(launchScene);

    Window win;
    const std::wstring title = playScene ? launchScene.stem().wstring() + L" | Lior Player"
                                        : L"Lior Engine 0.5";
    if (!win.create(instance, title.c_str())) {
        MessageBoxA(nullptr, win.failureReason.c_str(), "Lior Engine", MB_ICONERROR);
        return 1;
    }
    if (!win.createGL()) {
        MessageBoxA(nullptr, win.failureReason.c_str(), "Lior Engine", MB_ICONERROR);
        return 2;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    if (playScene) io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg].x = 0.075f;
    style.Colors[ImGuiCol_WindowBg].y = 0.086f;
    style.Colors[ImGuiCol_WindowBg].z = 0.125f;
    loadFont(win.hwnd);

    ImGui_ImplWin32_Init(win.hwnd);
    ImGui_ImplOpenGL3_Init("#version 330 core");
    gImGuiReady = true;

    Renderer renderer;
    if (!renderer.init()) {
        MessageBoxA(nullptr, "Falha ao inicializar o renderizador (veja o Console).",
                    "Lior Engine", MB_ICONERROR);
        return 3;
    }

    Editor editor;
    ArenaPlayer arena;
    if (playScene) {
        std::string json, error;
        setContentDirectory(launchScene.parent_path().string());
        loadMeshAssetsFromDir(contentDirectory() + "\\assets");
        if (!readSceneFile(launchScene, json, error) || !arena.scene.fromJson(json, &error) ||
            !script::start(arena.scene, &error)) {
            MessageBoxA(win.hwnd, error.c_str(), "Lior Player", MB_ICONERROR);
            return 4;
        }
        const auto name = launchScene.stem().u8string();
        arena.title.assign(name.begin(), name.end());
        arena.init();
    } else {
        editor.init();
        editor.attachWindow(win.hwnd);
        if (!launchScene.empty()) editor.openScene(launchScene);
        win.confirmClose = [&editor] { return editor.confirmClose(); };
    }

    auto previous = std::chrono::steady_clock::now();
    MSG msg = {};
    while (!win.shouldClose) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                win.shouldClose = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (win.shouldClose) break;

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - previous).count();
        previous = now;
        if (dt > 0.1f) dt = 0.1f;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        if (playScene) {
            arena.update(win, dt);
            const ImVec2 size = ImGui::GetMainViewport()->Size;
            renderer.render(arena.scene, arena.camera, int(size.x), int(size.y), 1,
                            false, -1, 0, -1, true);
            arena.draw(renderer.texture());
        } else {
            editor.update(dt);
            editor.draw();
            const Camera& cam = editor.playing ? editor.gameCam : editor.editorCam;
            int gizmoSel = editor.playing ? -1 : editor.scene.selected;
            renderer.render(editor.scene, cam, editor.viewportW, editor.viewportH, editor.ssaa,
                            editor.showGrid && !editor.playing, gizmoSel, editor.gizmoMode,
                            editor.gizmoHot, editor.playing);
            editor.viewportTexture = renderer.texture();
            editor.drawCalls = renderer.drawCalls;
        }

        ImGui::Render();
        // Limpa o buffer principal (o renderizador so limpa o FBO do viewport)
        gl::Viewport(0, 0, win.width, win.height);
        gl::ClearColor(0.075f, 0.086f, 0.125f, 1.0f);
        gl::Clear(gl::COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        win.present();
    }

    if (playScene) script::stop(arena.scene);
    else {
        if (editor.playing) editor.stop();
        editor.shutdown();
    }
    renderer.shutdown();
    clearMeshAssets();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    win.shutdown();
    return 0;
}
