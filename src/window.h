#pragma once
// Janela nativa Win32 + contexto OpenGL 3.3 (core profile)
#include <string>
#include <functional>
#include <windows.h>

namespace lior {

// definido em window.cpp; main.cpp liga apos inicializar o ImGui
extern bool gImGuiReady;

class Window {
public:
    HWND hwnd = nullptr;
    int width = 1600;
    int height = 950;
    bool shouldClose = false;
    std::string failureReason;
    std::function<bool()> confirmClose;

    bool create(HINSTANCE instance, const wchar_t* title);
    bool createGL(); // contexto 3.3 core + loader da engine
    void present();
    void shutdown();

private:
    HDC hdc = nullptr;
    static LRESULT CALLBACK wndProc(HWND, UINT, WPARAM, LPARAM);
};

// diretorio do .exe (para salvar editor_settings.json)
std::string exeDirectory();
std::string contentDirectory();
void setContentDirectory(const std::string& directory);

} // namespace lior
