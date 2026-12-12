#include "script.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <lua/lua.hpp>

#include <imgui.h>

#include "log.h"
#include "scene.h"
#include "window.h"

namespace lior {
namespace script {

// ------------------------------------------------------------------ arquivos

std::string scriptsDirectory() {
    std::string dir = contentDirectory() + "\\scripts";
    if (GetFileAttributesA(dir.c_str()) == INVALID_FILE_ATTRIBUTES)
        CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
}

static std::string withLuaExt(const std::string& name) {
    if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".lua") == 0) return name;
    return name + ".lua";
}

std::vector<std::string> listScripts() {
    std::vector<std::string> out;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((scriptsDirectory() + "\\*.lua").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                out.push_back(fd.cFileName);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string readScript(const std::string& name, std::string* err) {
    std::string path = scriptsDirectory() + "\\" + withLuaExt(name);
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        if (err) *err = "nao foi possivel abrir " + path;
        return {};
    }
    std::string out;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return out;
}

bool writeScript(const std::string& name, const std::string& content, std::string* err) {
    std::string path = scriptsDirectory() + "\\" + withLuaExt(name);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) {
        if (err) *err = "nao foi possivel gravar " + path;
        return false;
    }
    const bool wrote = fwrite(content.data(), 1, content.size(), f) == content.size();
    const bool closed = fclose(f) == 0;
    if ((!wrote || !closed) && err) *err = "falha ao gravar " + path;
    return wrote && closed;
}

bool deleteScript(const std::string& name) {
    return DeleteFileA((scriptsDirectory() + "\\" + withLuaExt(name)).c_str()) != 0;
}

std::string newScript(const std::string& name, std::string* err) {
    if (name.empty()) {
        if (err) *err = "escreva um nome para o script";
        return {};
    }
    std::string file = withLuaExt(name);
    std::string path = scriptsDirectory() + "\\" + file;
    if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (err) *err = "o arquivo " + file + " ja existe";
        return {};
    }
    char body[1024];
    snprintf(body, sizeof(body),
             "-- Script %s (Lior Engine)\n"
             "-- e = esta entidade: e.name, e.pos.x/.y/.z, e.rot, e.scl, e.color, e.fov, e.vars\n"
             "-- Callbacks: onStart(e) | onUpdate(e, dt) | onStop(e)\n"
             "-- Global: print(msg), time(), find(\"Nome\"), input.down(\"w\"), "
             "input.pressed(\"space\")\n"
             "\n"
             "function onStart(e)\n"
             "    print(\"iniciado: \" .. e.name)\n"
             "end\n"
             "\n"
             "function onUpdate(e, dt)\n"
             "    -- Exemplo: flutuar\n"
             "    -- e.pos.y = 1 + math.sin(time() * 2) * 0.5\n"
             "end\n",
             file.c_str());
    if (!writeScript(file, body, err)) return {};
    log::infof("Script criado: %s", file.c_str());
    return file;
}

// ------------------------------------------------------- estado Lua (Play)

namespace {

struct EntState {
    int idx = -1; // indice na cena (reatribuido por nome+script se a cena mudar)
    std::string name;
    std::string file;
    int envRef = LUA_NOREF; // ambiente do script (guards funcoes + globals)
    int varsRef = LUA_NOREF; // e.vars persistente
    bool errored = false;
};

lua_State* L = nullptr;
Scene* gScene = nullptr;
float gTime = 0.0f;
float pointerX = 0.0f;
float pointerY = 0.0f;
bool pointerFire = false;
std::string hud;
float flash = 0.0f;
std::vector<EntState> states;

// tabelas de entidade criadas na execucao atual (write-back ao terminar)
struct Touched {
    int ref;
    Entity* ent;
};
std::vector<Touched> touched;

void pushVec3Field(lua_State* Ls, const char* key, Vec3 v) {
    lua_createtable(Ls, 0, 3);
    lua_pushnumber(Ls, v.x);
    lua_setfield(Ls, -2, "x");
    lua_pushnumber(Ls, v.y);
    lua_setfield(Ls, -2, "y");
    lua_pushnumber(Ls, v.z);
    lua_setfield(Ls, -2, "z");
    lua_setfield(Ls, -2, key);
}

void pushVec4Field(lua_State* Ls, const char* key, Vec4 v) {
    lua_createtable(Ls, 0, 4);
    lua_pushnumber(Ls, v.x);
    lua_setfield(Ls, -2, "x");
    lua_pushnumber(Ls, v.y);
    lua_setfield(Ls, -2, "y");
    lua_pushnumber(Ls, v.z);
    lua_setfield(Ls, -2, "z");
    lua_pushnumber(Ls, v.w);
    lua_setfield(Ls, -2, "w");
    lua_setfield(Ls, -2, key);
}

bool readVec3Field(lua_State* Ls, int idx, const char* key, Vec3& out) {
    idx = lua_absindex(Ls, idx);
    lua_getfield(Ls, idx, key);
    bool ok = false;
    if (lua_istable(Ls, -1)) {
        lua_getfield(Ls, -1, "x");
        lua_getfield(Ls, -2, "y");
        lua_getfield(Ls, -3, "z");
        if (lua_isnumber(Ls, -3) && lua_isnumber(Ls, -2) && lua_isnumber(Ls, -1)) {
            out = {static_cast<float>(lua_tonumber(Ls, -3)),
                   static_cast<float>(lua_tonumber(Ls, -2)),
                   static_cast<float>(lua_tonumber(Ls, -1))};
            ok = true;
        }
        lua_pop(Ls, 3);
    }
    lua_pop(Ls, 1);
    return ok;
}

bool readVec4Field(lua_State* Ls, int idx, const char* key, Vec4& out) {
    idx = lua_absindex(Ls, idx);
    lua_getfield(Ls, idx, key);
    bool ok = false;
    if (lua_istable(Ls, -1)) {
        lua_getfield(Ls, -1, "x");
        lua_getfield(Ls, -2, "y");
        lua_getfield(Ls, -3, "z");
        lua_getfield(Ls, -4, "w");
        if (lua_isnumber(Ls, -4) && lua_isnumber(Ls, -3) && lua_isnumber(Ls, -2) &&
            lua_isnumber(Ls, -1)) {
            out = {static_cast<float>(lua_tonumber(Ls, -4)),
                   static_cast<float>(lua_tonumber(Ls, -3)),
                   static_cast<float>(lua_tonumber(Ls, -2)),
                   static_cast<float>(lua_tonumber(Ls, -1))};
            ok = true;
        }
        lua_pop(Ls, 4);
    }
    lua_pop(Ls, 1);
    return ok;
}

// Cria a tabela-entidade visivel ao script e a registra para write-back.
void pushEntityTable(lua_State* Ls, Entity& e, int varsRef) {
    lua_createtable(Ls, 0, 9);
    lua_pushlstring(Ls, e.name.data(), e.name.size());
    lua_setfield(Ls, -2, "name");
    pushVec3Field(Ls, "pos", e.pos);
    pushVec3Field(Ls, "rot", e.rot);
    pushVec3Field(Ls, "scl", e.scl);
    pushVec4Field(Ls, "color", e.color);
    lua_pushnumber(Ls, e.fov);
    lua_setfield(Ls, -2, "fov");
    const char* tname = e.type == EntityType::Plane    ? "plane"
                        : e.type == EntityType::Mesh   ? "mesh"
                        : e.type == EntityType::Camera ? "camera"
                                                       : "cube";
    lua_pushstring(Ls, tname);
    lua_setfield(Ls, -2, "type");
    if (varsRef != LUA_NOREF)
        lua_rawgeti(Ls, LUA_REGISTRYINDEX, varsRef);
    else
        lua_createtable(Ls, 0, 0);
    lua_setfield(Ls, -2, "vars");

    lua_pushvalue(Ls, -1); // copia para o registro (write-back depois da chamada)
    int ref = luaL_ref(Ls, LUA_REGISTRYINDEX);
    touched.push_back({ref, &e});
}

void writeBackTouched(lua_State* Ls) {
    for (auto& t : touched) {
        lua_rawgeti(Ls, LUA_REGISTRYINDEX, t.ref); // [tbl]
        readVec3Field(Ls, -1, "pos", t.ent->pos);
        readVec3Field(Ls, -1, "rot", t.ent->rot);
        readVec3Field(Ls, -1, "scl", t.ent->scl);
        readVec4Field(Ls, -1, "color", t.ent->color);
        lua_getfield(Ls, -1, "fov");
        if (lua_isnumber(Ls, -1)) t.ent->fov = static_cast<float>(lua_tonumber(Ls, -1));
        lua_pop(Ls, 1);
        lua_pop(Ls, 1); // tbl
        luaL_unref(Ls, LUA_REGISTRYINDEX, t.ref);
    }
    touched.clear();
}

// ------------------------------------------------------------- API do script

int l_print(lua_State* Ls) {
    std::string s;
    int n = lua_gettop(Ls);
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* str = luaL_tolstring(Ls, i, &len);
        s.append(str, len);
        lua_pop(Ls, 1);
        if (i < n) s += " ";
    }
    log::infof("[script] %s", s.c_str());
    return 0;
}

int l_time(lua_State* Ls) {
    lua_pushnumber(Ls, gTime);
    return 1;
}

int l_find(lua_State* Ls) {
    const char* nm = luaL_checkstring(Ls, 1);
    if (!gScene) {
        lua_pushnil(Ls);
        return 1;
    }
    auto& ents = gScene->entities;
    for (int i = 0; i < static_cast<int>(ents.size()); ++i) {
        if (ents[i].name == nm) {
            int varsRef = LUA_NOREF;
            for (const auto& st : states)
                if (!st.errored && st.name == ents[i].name && st.file == ents[i].script) {
                    varsRef = st.varsRef;
                    break;
                }
            pushEntityTable(Ls, ents[i], varsRef);
            return 1;
        }
    }
    lua_pushnil(Ls);
    return 1;
}

ImGuiKey keyFromName(const char* k) {
    if (!k || !k[0]) return ImGuiKey_None;
    if (!k[1]) {
        char c = k[0];
        if (c >= 'a' && c <= 'z') return static_cast<ImGuiKey>(ImGuiKey_A + (c - 'a'));
        if (c >= 'A' && c <= 'Z') return static_cast<ImGuiKey>(ImGuiKey_A + (c - 'A'));
        if (c >= '0' && c <= '9') return static_cast<ImGuiKey>(ImGuiKey_0 + (c - '0'));
    }
    struct Named {
        const char* n;
        ImGuiKey k;
    };
    static const Named table[] = {
        {"space", ImGuiKey_Space},        {"shift", ImGuiKey_LeftShift},
        {"ctrl", ImGuiKey_LeftCtrl},      {"alt", ImGuiKey_LeftAlt},
        {"tab", ImGuiKey_Tab},            {"esc", ImGuiKey_Escape},
        {"enter", ImGuiKey_Enter},        {"up", ImGuiKey_UpArrow},
        {"down", ImGuiKey_DownArrow},     {"left", ImGuiKey_LeftArrow},
        {"right", ImGuiKey_RightArrow},   {"f1", ImGuiKey_F1},
        {"f2", ImGuiKey_F2},              {"f3", ImGuiKey_F3},
        {"f4", ImGuiKey_F4},              {"f5", ImGuiKey_F5},
        {"f6", ImGuiKey_F6},              {"f7", ImGuiKey_F7},
        {"f8", ImGuiKey_F8},              {"f9", ImGuiKey_F9},
        {"f10", ImGuiKey_F10},            {"f11", ImGuiKey_F11},
        {"f12", ImGuiKey_F12},
    };
    for (const auto& t : table)
        if (std::strcmp(t.n, k) == 0) return t.k;
    return ImGuiKey_None;
}

int l_input_down(lua_State* Ls) {
    ImGuiKey k = keyFromName(luaL_optstring(Ls, 1, ""));
    lua_pushboolean(Ls, k != ImGuiKey_None && ImGui::IsKeyDown(k));
    return 1;
}

int l_input_pressed(lua_State* Ls) {
    if (std::strcmp(luaL_optstring(Ls, 1, ""), "mouse1") == 0) {
        lua_pushboolean(Ls, pointerFire);
        return 1;
    }
    ImGuiKey k = keyFromName(luaL_optstring(Ls, 1, ""));
    lua_pushboolean(Ls, k != ImGuiKey_None && ImGui::IsKeyPressed(k, false));
    return 1;
}

int l_pointer_delta(lua_State* Ls) {
    lua_pushnumber(Ls, pointerX);
    lua_pushnumber(Ls, pointerY);
    return 2;
}

int l_hud(lua_State* Ls) {
    hud = luaL_checkstring(Ls, 1);
    return 0;
}

int l_raycast(lua_State* Ls) {
    luaL_checktype(Ls, 1, LUA_TTABLE);
    luaL_checktype(Ls, 2, LUA_TTABLE);
    Vec3 origin;
    Vec3 direction;
    lua_createtable(Ls, 0, 2);
    lua_pushvalue(Ls, 1);
    lua_setfield(Ls, -2, "origin");
    lua_pushvalue(Ls, 2);
    lua_setfield(Ls, -2, "direction");
    if (!readVec3Field(Ls, -1, "origin", origin) ||
        !readVec3Field(Ls, -1, "direction", direction))
        return luaL_error(Ls, "raycast espera vetores {x, y, z}");
    lua_pop(Ls, 1);
    const float maxDistance = static_cast<float>(luaL_optnumber(Ls, 3, 100.0));
    const auto hit = gScene->raycast(origin, direction, maxDistance);
    if (!hit) {
        lua_pushnil(Ls);
        return 1;
    }
    const auto& name = gScene->entities[hit->entityIndex].name;
    lua_createtable(Ls, 0, 3);
    lua_pushlstring(Ls, name.data(), name.size());
    lua_setfield(Ls, -2, "name");
    lua_pushnumber(Ls, hit->distance);
    lua_setfield(Ls, -2, "distance");
    pushVec3Field(Ls, "position", hit->position);
    return 1;
}

int l_shot_flash(lua_State* Ls) {
    flash = lua_toboolean(Ls, 1) ? 0.22f : 0.09f;
    return 0;
}

// ---------------------------------------------------------- carga/execucao

bool resolve(EntState& st, Scene& scene) {
    auto& ents = scene.entities;
    if (st.idx >= 0 && st.idx < static_cast<int>(ents.size()) &&
        ents[st.idx].name == st.name && ents[st.idx].script == st.file)
        return true;
    for (int i = 0; i < static_cast<int>(ents.size()); ++i)
        if (ents[i].name == st.name && ents[i].script == st.file) {
            st.idx = i;
            return true;
        }
    st.idx = -1;
    return false; // entidade nao existe mais nesta cena
}

bool loadEntityScript(EntState& st, Entity& e, std::string* errOut) {
    std::string code = readScript(st.file, errOut);
    if (code.empty() && errOut && !errOut->empty()) return false;

    // ambiente proprio por entidade: globals do script nao vazam entre entidades
    lua_createtable(L, 0, 6); // env
    lua_newtable(L);          // metatable
    lua_pushglobaltable(L);
    lua_setfield(L, -2, "__index"); // setmetatable(env, {__index = _G})
    lua_setmetatable(L, -2);
    lua_pushcfunction(L, l_print);
    lua_setfield(L, -2, "print");
    lua_pushcfunction(L, l_time);
    lua_setfield(L, -2, "time");
    lua_pushcfunction(L, l_find);
    lua_setfield(L, -2, "find");
    lua_pushcfunction(L, l_raycast);
    lua_setfield(L, -2, "raycast");
    lua_pushcfunction(L, l_hud);
    lua_setfield(L, -2, "hud");
    lua_pushcfunction(L, l_shot_flash);
    lua_setfield(L, -2, "shotFlash");
    lua_createtable(L, 0, 3); // input
    lua_pushcfunction(L, l_input_down);
    lua_setfield(L, -2, "down");
    lua_pushcfunction(L, l_input_pressed);
    lua_setfield(L, -2, "pressed");
    lua_pushcfunction(L, l_pointer_delta);
    lua_setfield(L, -2, "mouseDelta");
    lua_setfield(L, -2, "input");
    lua_newtable(L); // e.vars persistente
    st.varsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_rawgeti(L, LUA_REGISTRYINDEX, st.varsRef);
    lua_setfield(L, -2, "vars");

    if (luaL_loadbufferx(L, code.data(), code.size(), st.file.c_str(), "t") != LUA_OK) {
        if (errOut) *errOut = lua_tostring(L, -1) ? lua_tostring(L, -1) : "erro ao carregar";
        lua_pop(L, 1); // erro
        lua_pop(L, 1); // env
        return false;
    }
    // [env, chunk] -> chunk._ENV = env
    lua_pushvalue(L, -2);
    lua_setupvalue(L, -2, 1);
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) { // executa o corpo do arquivo
        if (errOut) *errOut = lua_tostring(L, -1) ? lua_tostring(L, -1) : "erro ao executar";
        lua_pop(L, 1); // erro
        lua_pop(L, 1); // env
        return false;
    }
    st.envRef = luaL_ref(L, LUA_REGISTRYINDEX); // guarda env (pop)
    (void)e;
    return true;
}

void callCallback(EntState& st, Entity& e, const char* fn, float dt, bool withDt) {
    if (st.errored || st.envRef == LUA_NOREF) return;
    lua_rawgeti(L, LUA_REGISTRYINDEX, st.envRef); // [env]
    lua_getfield(L, -1, fn);                      // [env, fn]
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 2);
        return;
    }
    pushEntityTable(L, e, st.varsRef); // [env, fn, e]
    if (withDt) lua_pushnumber(L, dt); // [env, fn, e, dt]
    int rc = lua_pcall(L, withDt ? 2 : 1, 0, 0);
    if (rc != LUA_OK) {
        const char* msg = lua_tostring(L, -1);
        log::errorf("Script '%s' [%s] em '%s': %s", st.file.c_str(), fn, e.name.c_str(),
                    msg ? msg : "erro desconhecido");
        lua_pop(L, 1); // erro
        st.errored = true;
    }
    writeBackTouched(L); // [env]
    lua_pop(L, 1);       // env
}

} // namespace

// ------------------------------------------------------------ interface

bool start(Scene& scene, std::string* err) {
    if (L) stop(scene);
    L = luaL_newstate();
    if (!L) {
        if (err) *err = "falha ao criar o estado Lua";
        return false;
    }
    luaL_openlibs(L);
    gScene = &scene;
    gTime = 0.0f;
    hud.clear();
    flash = 0.0f;
    states.clear();

    for (int i = 0; i < static_cast<int>(scene.entities.size()); ++i) {
        Entity& e = scene.entities[i];
        if (e.script.empty()) continue;
        EntState st;
        st.idx = i;
        st.name = e.name;
        st.file = e.script;
        std::string lerr;
        if (!loadEntityScript(st, e, &lerr)) {
            log::errorf("Script '%s' em '%s': %s", e.script.c_str(), e.name.c_str(),
                        lerr.c_str());
            if (st.varsRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st.varsRef);
            continue;
        }
        callCallback(st, e, "onStart", 0.0f, false);
        states.push_back(st);
    }
    if (!states.empty())
        log::infof("Scripts ativos: %d (Pare com F5 ou o botao Parar)",
                   static_cast<int>(states.size()));
    return true;
}

void update(Scene& scene, float dt) {
    if (!L) return;
    gTime += dt;
    flash = std::max(0.0f, flash - dt);
    for (auto& st : states) {
        if (st.errored) continue;
        if (!resolve(st, scene)) continue;
        callCallback(st, scene.entities[st.idx], "onUpdate", dt, true);
    }
}

void stop(Scene& scene) {
    if (!L) return;
    for (auto& st : states) {
        if (st.errored) continue;
        if (!resolve(st, scene)) continue;
        callCallback(st, scene.entities[st.idx], "onStop", 0.0f, false);
    }
    writeBackTouched(L);
    states.clear();
    gScene = nullptr;
    lua_close(L);
    L = nullptr;
    log::infof("Scripts parados");
}

bool active() { return L != nullptr; }

void setPointerInput(float dx, float dy, bool fire) {
    pointerX = dx;
    pointerY = dy;
    pointerFire = fire;
}

const std::string& hudText() { return hud; }
float shotFlash() { return flash; }

} // namespace script
} // namespace lior
