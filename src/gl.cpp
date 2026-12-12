#include "gl.h"

#include <windows.h>

#include "log.h"

namespace lior {
namespace gl {

#define LIOR_GL_DEF(ret, name, ...) PFN_##name name = nullptr;
LIOR_GL_FUNC_LIST(LIOR_GL_DEF)
#undef LIOR_GL_DEF

static FARPROC getProc(const char* name) {
    FARPROC p = wglGetProcAddress(name);
    auto v = reinterpret_cast<std::uintptr_t>(p);
    // wglGetProcAddress devolve lixo (1, 2, 3 ou -1) quando nao existe
    if (v > 3 && v != static_cast<std::uintptr_t>(-1)) return p;
    HMODULE mod = GetModuleHandleA("opengl32.dll");
    if (!mod) mod = LoadLibraryA("opengl32.dll");
    return mod ? GetProcAddress(mod, name) : nullptr;
}

bool loadFunctions() {
    bool ok = true;
    int missing = 0;
#define LIOR_GL_LOAD(ret, name, ...)                                             \
    name = reinterpret_cast<PFN_##name>(getProc("gl" #name));                    \
    if (!name) {                                                                 \
        log::errorf("OpenGL: funcao nao encontrada: gl%s", #name);               \
        ok = false;                                                              \
        ++missing;                                                               \
    }
    LIOR_GL_FUNC_LIST(LIOR_GL_LOAD)
#undef LIOR_GL_LOAD
    if (ok) log::infof("OpenGL: %d funcoes carregadas", 104);
    return ok;
}

} // namespace gl
} // namespace lior
