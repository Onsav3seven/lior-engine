#pragma once
// Log interno da engine — alimenta o painel Console do editor
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>
#include <windows.h>

namespace lior {

struct LogEntry {
    int level = 0; // 0 = info, 1 = aviso, 2 = erro
    std::string text;
};

namespace log {

inline std::vector<LogEntry>& entries() {
    static std::vector<LogEntry> e;
    return e;
}

// arquivo da sessao atual (lior.log ao lado do .exe) — aberto uma vez, regravado
// a cada execucao. Serve para conferir erros de script/console depois de fechar.
inline FILE* sessionFile() {
    static FILE* f = []() -> FILE* {
        char path[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, path, MAX_PATH);
        std::string p(path);
        size_t slash = p.find_last_of("\\/");
        p = (slash == std::string::npos ? std::string("./") : p.substr(0, slash + 1)) + "lior.log";
        return fopen(p.c_str(), "wb");
    }();
    return f;
}

inline void vpush(int level, const char* fmt, va_list args) {
    char buf[2048];
    vsnprintf(buf, sizeof(buf), fmt, args);
    auto& v = entries();
    v.push_back({level, buf});
    if (v.size() > 800) v.erase(v.begin(), v.begin() + 200);
    OutputDebugStringA("[Lior] ");
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
    if (FILE* f = sessionFile()) {
        fprintf(f, "%s\n", buf);
        fflush(f);
    }
}

inline void infof(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vpush(0, fmt, args);
    va_end(args);
}
inline void warnf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vpush(1, fmt, args);
    va_end(args);
}
inline void errorf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vpush(2, fmt, args);
    va_end(args);
}

} // namespace log
} // namespace lior
