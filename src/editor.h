#pragma once
// Editor da Lior Engine — painéis dockables, Play/Stop e painel de IA
#include <future>
#include <filesystem>
#include <string>

#include "ai_client.h"
#include "camera.h"
#include "scene.h"

namespace lior {

class Editor {
public:
    Scene scene;
    Camera editorCam;
    Camera gameCam;
    bool playing = false;

    // preferências de exibição
    bool showGrid = true;
    int ssaa = 1;
    bool showStats = true;

    // IA
    AiSettings ai;
    int aiMode = 0; // 0 = conversar, 1 = gerar cena (JSON)
    std::string aiPrompt;
    std::string aiOutput;
    std::string aiLastError;
    bool aiBusy = false;
    std::future<std::string> aiFuture;

    // viewport (preenchidos por draw/render)
    int viewportW = 0;
    int viewportH = 0;
    bool viewportHovered = false;
    unsigned long long viewportTexture = 0;
    int drawCalls = 0;

    // gizmo de transformacao no viewport
    int gizmoMode = 0; // 0 = mover, 1 = rotacionar, 2 = escalar
    int gizmoHot = -1; // eixo em destaque (-2 = centro, -1 = nenhum)

    // jogo (Play)
    int score = 0;
    int totalCollect = 0;
    bool won = false;

    float fps = 0.0f;
    bool showAbout = false;

    void init();
    void shutdown();        // salva editor_settings.json
    void update(float dt);  // input de câmera + simulação
    void draw();            // UI completa (dentro do frame do ImGui)

    void play();
    void stop();
    void attachWindow(void* handle);
    bool openScene(const std::filesystem::path& path);
    bool confirmClose();

private:
    Scene playSnapshot;
    void* windowHandle = nullptr;
    std::filesystem::path scenePath;
    std::string savedScene;
    std::vector<std::string> assetFiles;
    bool assetsScanned = false;
    void useSceneFolder(const std::filesystem::path& path);
    void updateTitle();
    bool confirmDiscard();
    bool saveScene(bool choosePath);
    void chooseScene();
    void newScene();
    void previewScene();
    Camera savedEditorCam;
    bool dockInitialized = false;

    // gizmo: arrasto em andamento
    bool gizmoDrag = false;
    int dragAxis = -1; // 0..2 eixo, -2 centro, -1 corpo (arrasto da entidade)
    Vec3 dragStartPos{};
    Vec3 dragStartScale{};
    Vec3 dragStartRot{};
    Vec3 dragPlaneO{}; // origem/normais do plano de arrasto
    Vec3 dragPlaneN{0, 1, 0};
    float dragStartAngle = 0.0f;
    Vec2 dragMouseStart{};
    Vec2 viewportImageMin{}; // canto superior esquerdo da imagem do viewport
    bool imageHovered = false; // mouse sobre a imagem (frame anterior)
    bool gizmoUIHovered = false; // mouse sobre os botoes do gizmo

    // painel Scripts
    std::string scriptSelected;
    std::string scriptText;
    bool scriptDirty = false;

    void setupDock();
    void drawMenuBar();
    void drawToolbar();
    void drawViewport();
    void drawHierarchy();
    void drawInspector();
    void drawConsole();
    void drawScripts();
    void drawAssets();
    void drawAi();
    void drawAbout();

    void settingsLoad();
    void settingsSave();
    void aiSend();
    void aiPoll();
    void generateRingLocal();

    // gizmo / viewport
    float gizmoSize(const Vec3& pos) const;
    void gizmoInput();     // hover + inicio de arrasto + clique em entidade
    void gizmoDragApply(); // aplica o arrasto corrente
    void beginBodyDrag(const Vec3& hitPoint);
};

} // namespace lior
