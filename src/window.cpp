#include "window.h"

#include <string>

#include <backends/imgui_impl_win32.h>

#include "gl.h"
#include "log.h"

// O header do backend declara isso dentro de '#if 0' de proposito — copiar aqui.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

namespace lior {

bool gImGuiReady = false;

static Window* g_window = nullptr;
static wchar_t kClassName[] = L"LiorEngineWindowClass";

std::string exeDirectory() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string p(buf);
    auto slash = p.find_last_of("\\/");
    return (slash == std::string::npos) ? std::string(".") : p.substr(0, slash);
}

static std::string projectContentDirectory;

std::string contentDirectory() {
    return projectContentDirectory.empty() ? exeDirectory() : projectContentDirectory;
}

void setContentDirectory(const std::string& directory) {
    projectContentDirectory = directory;
}

LRESULT CALLBACK Window::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (gImGuiReady && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return true;
    switch (msg) {
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED && g_window) {
                g_window->width = static_cast<int>(LOWORD(lp));
                g_window->height = static_cast<int>(HIWORD(lp));
            }
            return 0;
        case WM_CLOSE:
            if (g_window && g_window->confirmClose && !g_window->confirmClose()) return 0;
            break;
        case WM_DESTROY:
            if (g_window) g_window->shouldClose = true;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool Window::create(HINSTANCE instance, const wchar_t* title) {
    g_window = this;

    // DPI: evita interface borrada em monitores com escala
    using SetCtxFn = BOOL(WINAPI*)(HANDLE);
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (auto setCtx = reinterpret_cast<SetCtxFn>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"))) {
        setCtx(reinterpret_cast<HANDLE>(-4)); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    } else {
        SetProcessDPIAware();
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        failureReason = "RegisterClassW falhou";
        return false;
    }

    DWORD style = WS_OVERLAPPEDWINDOW;
    // Ajusta ao monitor: nunca maior que a tela (notebooks 1366x768 etc.)
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int clientW = (width < screenW - 32) ? width : screenW - 32;
    int clientH = (height < screenH - 72) ? height : screenH - 72;
    RECT r = {0, 0, clientW, clientH};
    AdjustWindowRect(&r, style, FALSE);
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    int x = (screenW - w) / 2;
    int y = (screenH - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    hwnd = CreateWindowExW(0, kClassName, title, style, x, y, w, h, nullptr, nullptr, instance,
                           nullptr);
    if (!hwnd) {
        failureReason = "CreateWindowExW falhou";
        return false;
    }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    return true;
}

// --- Contexto OpenGL moderno (bootstrap classico do WGL) ---

using PFNWGLCHOOSEPIXELFORMATARBPROC = BOOL(WINAPI*)(HDC, const int*, const FLOAT*, UINT, int*,
                                                     UINT*);
using PFNWGLCREATECONTEXTATTRIBSARBPROC = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
using PFNWGLSWAPINTERVALEXTPROC = BOOL(WINAPI*)(int);

bool Window::createGL() {
    hdc = GetDC(hwnd);
    if (!hdc) {
        failureReason = "GetDC falhou";
        return false;
    }

    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    // iLayerPFD = 0 (PFD_MAIN_PLANE) — campo nao existe no MinGW, zero por init

    int pf = ChoosePixelFormat(hdc, &pfd);
    if (!pf || !SetPixelFormat(hdc, pf, &pfd)) {
        failureReason = "SetPixelFormat falhou";
        return false;
    }

    // Contexto legado apenas para obter as funcoes ARB
    HGLRC legacy = wglCreateContext(hdc);
    if (!legacy || !wglMakeCurrent(hdc, legacy)) {
        failureReason = "wglCreateContext (legado) falhou";
        return false;
    }
    auto chooseARB = reinterpret_cast<PFNWGLCHOOSEPIXELFORMATARBPROC>(
        wglGetProcAddress("wglChoosePixelFormatARB"));
    auto createCtxARB = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
        wglGetProcAddress("wglCreateContextAttribsARB"));

    HGLRC modern = nullptr;
    if (chooseARB && createCtxARB) {
        const int baseAttribs[] = {
            0x2001, 1,                    // WGL_DRAW_TO_WINDOW_ARB
            0x2010, 1,                    // WGL_SUPPORT_OPENGL_ARB
            0x2011, 1,                    // WGL_DOUBLE_BUFFER_ARB
            0x2013, 0x202B,               // WGL_PIXEL_TYPE_ARB = RGBA
            0x2014, 32,                   // WGL_COLOR_BITS_ARB
            0x2022, 24,                   // WGL_DEPTH_BITS_ARB
            0x2042, 4,                    // WGL_SAMPLES_ARB (4x MSAA)
            0};
        const int noSamples[] = {
            0x2001, 1, 0x2010, 1, 0x2011, 1, 0x2013, 0x202B, 0x2014, 32, 0x2022, 24, 0};
        int chosen = 0;
        UINT num = 0;
        BOOL ok = chooseARB(hdc, baseAttribs, nullptr, 1, &chosen, &num);
        if (!ok || num == 0) {
            ok = chooseARB(hdc, noSamples, nullptr, 1, &chosen, &num);
        }
        if (ok && num > 0) {
            SetPixelFormat(hdc, chosen, &pfd);
            const int ctxAttribs[] = {0x2091, 3, 0x2092, 3,           // versao 3.3
                                      0x9126, 0x00000001,             // perfil CORE
                                      0};
            modern = createCtxARB(hdc, nullptr, ctxAttribs);
            if (!modern) {
                const int loose[] = {0x2091, 3, 0x2092, 3, 0};
                modern = createCtxARB(hdc, nullptr, loose);
            }
        }
    }

    if (!modern) {
        // fallback: contexto legado 2.1 (drivers antigos)
        log::warnf("OpenGL 3.3 indisponivel — usando contexto legado");
        modern = legacy;
        legacy = nullptr;
    }

    if (!wglMakeCurrent(hdc, modern)) {
        failureReason = "wglMakeCurrent falhou";
        return false;
    }
    if (legacy) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(legacy);
        wglMakeCurrent(hdc, modern);
    }

    if (!gl::loadFunctions()) {
        failureReason = "Falha ao carregar funcoes do OpenGL";
        return false;
    }
    auto ver = reinterpret_cast<const char*>(gl::GetString(gl::VERSION));
    auto renderer = reinterpret_cast<const char*>(gl::GetString(gl::RENDERER));
    log::infof("OpenGL %s — %s", ver ? ver : "?", renderer ? renderer : "?");

    auto swapInterval = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(
        wglGetProcAddress("wglSwapIntervalEXT"));
    if (swapInterval) swapInterval(1); // vsync

    return true;
}

void Window::present() { SwapBuffers(hdc); }

void Window::shutdown() {
    if (hdc) {
        wglMakeCurrent(nullptr, nullptr);
        ReleaseDC(hwnd, hdc);
        hdc = nullptr;
    }
    if (hwnd) {
        DestroyWindow(hwnd);
        hwnd = nullptr;
    }
}

} // namespace lior
