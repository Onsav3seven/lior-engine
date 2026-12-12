#include "mesh_import.h"

#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#include "log.h"

namespace lior {

using json = nlohmann::json;

namespace {

// ---------------------------------------------------------------- utilitarios

std::string lowerExt(const std::string& path) {
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string e = path.substr(dot);
    for (char& c : e) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return e;
}

std::string dirOf(const std::string& path) {
    auto s = path.find_last_of("\\/");
    return s == std::string::npos ? std::string() : path.substr(0, s + 1);
}

std::string fileNameOf(const std::string& path) {
    auto s = path.find_last_of("\\/");
    return s == std::string::npos ? path : path.substr(s + 1);
}

bool readFileBytes(const std::string& path, std::vector<unsigned char>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !out.empty();
}

std::vector<unsigned char> base64Decode(const std::string& in) {
    static int table[256];
    static bool init = false;
    if (!init) {
        memset(table, -1, sizeof(table));
        const char* alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) table[static_cast<unsigned char>(alpha[i])] = i;
        init = true;
    }
    std::vector<unsigned char> out;
    out.reserve(in.size() * 3 / 4 + 3);
    int val = 0, bits = -8;
    for (unsigned char c : in) {
        if (c == '=' || c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        int d = table[c];
        if (d < 0) continue;
        val = (val << 6) + d;
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<unsigned char>((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

std::string percentDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            char hex[3] = {s[i + 1], s[i + 2], 0};
            out.push_back(static_cast<char>(strtol(hex, nullptr, 16)));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

// ------------------------------------------------------------------- matematica

Mat4 quatToMat4(float x, float y, float z, float w) {
    Mat4 r = Mat4::identity();
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, yz = y * z;
    float wx = w * x, wy = w * y, wz = w * z;
    r.m[0] = 1 - 2 * (yy + zz);
    r.m[1] = 2 * (xy + wz);
    r.m[2] = 2 * (xz - wy);
    r.m[4] = 2 * (xy - wz);
    r.m[5] = 1 - 2 * (xx + zz);
    r.m[6] = 2 * (yz + wx);
    r.m[8] = 2 * (xz + wy);
    r.m[9] = 2 * (yz - wx);
    r.m[10] = 1 - 2 * (xx + yy);
    return r;
}

// Normal transformada pela inversa-transposta da parte 3x3 da matriz.
Vec3 transformNormal(const Mat4& m, Vec3 n) {
    float a = m.m[0], b = m.m[4], c = m.m[8];
    float d = m.m[1], e = m.m[5], f = m.m[9];
    float g = m.m[2], h = m.m[6], i = m.m[10];
    // cofatores da matriz C (linhas [a b c; d e f; g h i])
    float C00 = e * i - f * h, C01 = -(d * i - f * g), C02 = d * h - e * g;
    float C10 = -(b * i - c * h), C11 = a * i - c * g, C12 = -(a * h - b * g);
    float C20 = b * f - c * e, C21 = -(a * f - c * d), C22 = a * e - b * d;
    float det = a * C00 + b * C01 + c * C02;
    if (fabsf(det) < 1e-12f) return normalize(n);
    // inversa-transposta = cofatores / det
    Vec3 r{C00 * n.x + C01 * n.y + C02 * n.z, C10 * n.x + C11 * n.y + C12 * n.z,
           C20 * n.x + C21 * n.y + C22 * n.z};
    return normalize(r);
}

Vec3 transformPoint(const Mat4& m, Vec3 p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

// ------------------------------------------------------------------------ OBJ

struct ObjIdx {
    int v = 0, vt = 0, vn = 0;
};

bool parseObjToken(const std::string& tok, ObjIdx& out) {
    out = {};
    size_t s1 = tok.find('/');
    if (s1 == std::string::npos) {
        out.v = atoi(tok.c_str());
        return out.v != 0;
    }
    out.v = atoi(tok.substr(0, s1).c_str());
    size_t s2 = tok.find('/', s1 + 1);
    if (s2 == std::string::npos) {
        if (s1 + 1 < tok.size()) out.vt = atoi(tok.c_str() + s1 + 1);
        return out.v != 0;
    }
    if (s2 > s1 + 1) out.vt = atoi(tok.substr(s1 + 1, s2 - s1 - 1).c_str());
    out.vn = atoi(tok.c_str() + s2 + 1);
    return out.v != 0;
}

int resolveIdx(int idx, size_t pool) {
    if (idx > 0) return idx - 1;
    if (idx < 0) return static_cast<int>(pool) + idx;
    return -1;
}

bool loadMtl(const std::string& mtlPath, ImportedModel& out,
             std::map<std::string, int>& nameMap) {
    std::ifstream in(mtlPath);
    if (!in) return false;
    std::string line, curName;
    int curIdx = -1;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "newmtl") {
            ss >> curName;
            ImportMaterial m;
            curIdx = static_cast<int>(out.mats.size());
            out.mats.push_back(m);
            if (!curName.empty()) nameMap[curName] = curIdx;
        } else if (tag == "Kd" && curIdx >= 0) {
            float r, g, b;
            if (ss >> r >> g >> b) out.mats[curIdx].baseColor = {r, g, b, 1.0f};
        } else if (tag == "map_Kd" && curIdx >= 0) {
            std::string texFile;
            std::getline(ss, texFile);
            // remove opcoes comuns do map_Kd (ex.: -s 1 1 1 arquivo.png)
            auto last = texFile.find_last_of(" \\t");
            if (last != std::string::npos) texFile = texFile.substr(last + 1);
            while (!texFile.empty() && (texFile.back() == '\r' || texFile.back() == ' '))
                texFile.pop_back();
            if (!texFile.empty()) {
                std::string full = dirOf(mtlPath) + percentDecode(texFile);
                int w = 0, h = 0, comp = 0;
                std::vector<unsigned char> bytes;
                if (readFileBytes(full, bytes)) {
                    unsigned char* px =
                        stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h,
                                              &comp, 4);
                    if (px) {
                        out.mats[curIdx].pixels.assign(px, px + static_cast<size_t>(w) * h * 4);
                        out.mats[curIdx].texW = w;
                        out.mats[curIdx].texH = h;
                        stbi_image_free(px);
                    }
                }
            }
        }
    }
    return true;
}

bool importObj(const std::string& path, ImportedModel& out, std::string* err) {
    std::ifstream in(path);
    if (!in) {
        if (err) *err = "nao foi possivel abrir: " + path;
        return false;
    }
    std::vector<Vec3> P, N;
    std::vector<Vec2> T;
    std::vector<Vec3> Pcol; // cor por vertice (estensao nao oficial usada por alguns exporters)
    out.mats.push_back({});
    std::map<std::string, int> matNames;
    int curMat = 0;
    unsigned subStart = 0;
    std::string line;

    auto flushSub = [&]() {
        if (out.indices.size() > subStart) {
            out.subs.push_back({curMat, subStart,
                                static_cast<unsigned>(out.indices.size() - subStart)});
            subStart = static_cast<unsigned>(out.indices.size());
        }
    };

    auto corner = [&](const ObjIdx& id) -> Vertex {
        Vertex v{};
        int pi = resolveIdx(id.v, P.size());
        if (pi >= 0 && pi < static_cast<int>(P.size())) {
            v.px = P[pi].x;
            v.py = P[pi].y;
            v.pz = P[pi].z;
            if (pi < static_cast<int>(Pcol.size())) {
                v.r = Pcol[pi].x;
                v.g = Pcol[pi].y;
                v.b = Pcol[pi].z;
            } else {
                v.r = v.g = v.b = 1.0f;
            }
        }
        v.a = 1.0f;
        int ti = resolveIdx(id.vt, T.size());
        if (ti >= 0 && ti < static_cast<int>(T.size())) {
            v.u = T[ti].x;
            v.v = T[ti].y;
        }
        int ni = resolveIdx(id.vn, N.size());
        if (!N.empty() && ni >= 0 && ni < static_cast<int>(N.size())) {
            v.nx = N[ni].x;
            v.ny = N[ni].y;
            v.nz = N[ni].z;
        }
        return v;
    };

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") {
            Vec3 p{};
            ss >> p.x >> p.y >> p.z;
            float r, g, b;
            if (ss >> r >> g >> b) Pcol.push_back({r, g, b});
            P.push_back(p);
        } else if (tag == "vn") {
            Vec3 n{};
            ss >> n.x >> n.y >> n.z;
            N.push_back(n);
        } else if (tag == "vt") {
            Vec2 t{};
            ss >> t.x >> t.y;
            T.push_back(t);
        } else if (tag == "mtllib") {
            std::string rest;
            std::getline(ss, rest);
            while (!rest.empty() && (rest.front() == ' ' || rest.front() == '"')) rest.erase(0, 1);
            while (!rest.empty() && (rest.back() == '"' || rest.back() == '\r')) rest.pop_back();
            loadMtl(dirOf(path) + rest, out, matNames);
        } else if (tag == "usemtl") {
            std::string name;
            ss >> name;
            flushSub();
            auto it = matNames.find(name);
            curMat = (it != matNames.end()) ? it->second : 0;
        } else if (tag == "f") {
            std::vector<ObjIdx> face;
            std::string tok;
            while (ss >> tok) {
                ObjIdx id;
                if (parseObjToken(tok, id)) face.push_back(id);
            }
            if (face.size() < 3) continue;
            unsigned base = static_cast<unsigned>(out.verts.size());
            for (size_t i = 0; i < face.size(); ++i) out.verts.push_back(corner(face[i]));
            // triangulacao em leque (fan)
            for (size_t i = 1; i + 1 < face.size(); ++i) {
                unsigned i0 = base, i1 = base + static_cast<unsigned>(i),
                         i2 = base + static_cast<unsigned>(i + 1);
                if (N.empty()) { // sem normais no arquivo -> normal por face (flat)
                    Vec3 a{out.verts[i0].px, out.verts[i0].py, out.verts[i0].pz};
                    Vec3 b{out.verts[i1].px, out.verts[i1].py, out.verts[i1].pz};
                    Vec3 c{out.verts[i2].px, out.verts[i2].py, out.verts[i2].pz};
                    Vec3 n = normalize(cross(b - a, c - a));
                    for (unsigned idx : {i0, i1, i2}) {
                        out.verts[idx].nx = n.x;
                        out.verts[idx].ny = n.y;
                        out.verts[idx].nz = n.z;
                    }
                }
                out.indices.push_back(i0);
                out.indices.push_back(i1);
                out.indices.push_back(i2);
            }
        }
    }
    flushSub();
    if (out.indices.empty()) {
        if (err) *err = "OBJ sem faces: " + path;
        return false;
    }
    // normaliza normais ausentes (fallback para cima)
    for (auto& v : out.verts) {
        float len = sqrtf(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz);
        if (len < 1e-6f) {
            v.nx = 0;
            v.ny = 1;
            v.nz = 0;
        } else {
            v.nx /= len;
            v.ny /= len;
            v.nz /= len;
        }
    }
    out.triangleCount = static_cast<int>(out.indices.size() / 3);
    return true;
}

// --------------------------------------------------------------------- glTF/GLB

int componentSize(int ct) {
    switch (ct) {
        case 5120:
        case 5121: return 1;
        case 5122:
        case 5123: return 2;
        case 5124:
        case 5125:
        case 5126: return 4;
        default: return 0;
    }
}

float readCompF(const unsigned char* p, int ct, bool norm) {
    switch (ct) {
        case 5126: {
            float f;
            memcpy(&f, p, 4);
            return f;
        }
        case 5121: return norm ? p[0] / 255.0f : static_cast<float>(p[0]);
        case 5123: {
            unsigned short v;
            memcpy(&v, p, 2);
            return norm ? v / 65535.0f : static_cast<float>(v);
        }
        case 5120: return norm ? (*reinterpret_cast<const signed char*>(p)) / 127.0f
                               : static_cast<float>(*reinterpret_cast<const signed char*>(p));
        case 5122: {
            short v;
            memcpy(&v, p, 2);
            return norm ? v / 32767.0f : static_cast<float>(v);
        }
        case 5125: {
            unsigned int v;
            memcpy(&v, p, 4);
            return static_cast<float>(v);
        }
        default: return 0.0f;
    }
}

unsigned int readCompU(const unsigned char* p, int ct) {
    switch (ct) {
        case 5121: return p[0];
        case 5123: {
            unsigned short v;
            memcpy(&v, p, 2);
            return v;
        }
        case 5125: {
            unsigned int v;
            memcpy(&v, p, 4);
            return v;
        }
        case 5120: return static_cast<unsigned int>(static_cast<int>(*reinterpret_cast<const signed char*>(p)));
        case 5122: {
            short v;
            memcpy(&v, p, 2);
            return static_cast<unsigned int>(v);
        }
        default: return 0;
    }
}

struct AccView {
    const unsigned char* p = nullptr;
    int count = 0;
    int numComp = 0;
    int compType = 0;
    bool norm = false;
    int stride = 0;
    bool valid() const { return p != nullptr && count > 0 && numComp > 0; }
};

bool importGltf(const std::string& path, ImportedModel& out, std::string* err) {
    std::vector<unsigned char> file;
    if (!readFileBytes(path, file)) {
        if (err) *err = "nao foi possivel abrir: " + path;
        return false;
    }
    json j;
    std::vector<unsigned char> glbBin;
    if (lowerExt(path) == ".glb") {
        if (file.size() < 12) {
            if (err) *err = "GLB truncado";
            return false;
        }
        uint32_t magic = 0, version = 0;
        memcpy(&magic, file.data(), 4);
        memcpy(&version, file.data() + 4, 4);
        if (magic != 0x46546C67) { // 'glTF'
            if (err) *err = "arquivo nao e um GLB valido";
            return false;
        }
        size_t off = 12;
        while (off + 8 <= file.size()) {
            uint32_t clen = 0, ctype = 0;
            memcpy(&clen, file.data() + off, 4);
            memcpy(&ctype, file.data() + off + 4, 4);
            off += 8;
            if (off + clen > file.size()) break;
            if (ctype == 0x4E4F534A) { // 'JSON'
                std::string js(reinterpret_cast<char*>(file.data() + off), clen);
                j = json::parse(js, nullptr, false);
            } else if (ctype == 0x004E4942) { // 'BIN\0'
                glbBin.assign(file.begin() + static_cast<long>(off),
                              file.begin() + static_cast<long>(off + clen));
            }
            off += clen;
        }
        if (j.is_discarded()) {
            if (err) *err = "chunk JSON do GLB invalido";
            return false;
        }
    } else {
        std::string js(file.begin(), file.end());
        j = json::parse(js, nullptr, false);
        if (j.is_discarded()) {
            if (err) *err = "JSON invalido no arquivo .gltf";
            return false;
        }
    }

    // Draco = malha comprimida (exige extensao do decoder — avisa o usuario)
    if (j.contains("extensionsRequired")) {
        for (const auto& e : j["extensionsRequired"]) {
            if (e.get<std::string>() == "KHR_draco_mesh_compression") {
                if (err)
                    *err =
                        "Draco (compressao) detectado — re-exporte do Blender sem 'Draco' "
                        "(Export glTF > Compression: Disabled)";
                return false;
            }
        }
    }

    std::string baseDir = dirOf(path);

    // buffers (GLB / data URI / arquivo externo)
    std::vector<std::vector<unsigned char>> buffers;
    for (const auto& b : j.value("buffers", json::array())) {
        std::vector<unsigned char> data;
        if (b.contains("uri")) {
            std::string uri = b["uri"].get<std::string>();
            if (uri.rfind("data:", 0) == 0) {
                auto comma = uri.find("base64,");
                if (comma != std::string::npos)
                    data = base64Decode(uri.substr(comma + 7));
                else
                    data.assign(uri.begin() + 5, uri.end());
            } else {
                std::string rel = percentDecode(uri);
                if (!readFileBytes(baseDir + rel, data)) {
                    if (err) *err = "buffer externo nao encontrado: " + rel;
                    return false;
                }
            }
        } else {
            data = glbBin;
        }
        buffers.push_back(std::move(data));
    }

    auto getAcc = [&](int idx, AccView& av, bool required) -> bool {
        av = {};
        if (idx < 0 || !j.contains("accessors") || idx >= static_cast<int>(j["accessors"].size())) {
            return !required;
        }
        const json& a = j["accessors"][idx];
        av.count = a.value("count", 0);
        av.compType = a.value("componentType", 5126);
        std::string type = a.value("type", std::string("SCALAR"));
        av.numComp = type == "SCALAR"    ? 1
                     : type == "VEC2"    ? 2
                     : type == "VEC3"    ? 3
                     : type == "VEC4"    ? 4
                     : type == "MAT4"    ? 16
                                         : 0;
        av.norm = a.value("normalized", false);
        if (!a.contains("bufferView")) return !required; // zeros
        int bvIdx = a["bufferView"].get<int>();
        if (!j.contains("bufferViews") || bvIdx < 0 ||
            bvIdx >= static_cast<int>(j["bufferViews"].size()))
            return !required;
        const json& bv = j["bufferViews"][bvIdx];
        int bufIdx = bv.value("buffer", 0);
        if (bufIdx < 0 || bufIdx >= static_cast<int>(buffers.size())) return !required;
        const auto& buf = buffers[bufIdx];
        size_t base = static_cast<size_t>(bv.value("byteOffset", 0)) +
                      static_cast<size_t>(a.value("byteOffset", 0));
        int compSize = componentSize(av.compType);
        if (compSize == 0 || av.numComp == 0 || av.count == 0) return !required;
        int tight = compSize * av.numComp;
        av.stride = bv.value("byteStride", 0);
        if (av.stride <= 0) av.stride = tight;
        size_t need = av.count > 0 ? static_cast<size_t>(av.count - 1) * av.stride + tight : 0;
        if (base + need > buf.size()) return !required;
        av.p = buf.data() + base;
        return true;
    };

    // imagens (texturas embutidas ou externas)
    struct Img {
        int w = 0, h = 0;
        std::vector<unsigned char> rgba;
    };
    std::vector<Img> images;
    if (j.contains("images")) {
        for (const auto& im : j["images"]) {
            Img img;
            std::vector<unsigned char> bytes;
            if (im.contains("bufferView")) {
                int bvIdx = im["bufferView"].get<int>();
                if (bvIdx >= 0 && bvIdx < static_cast<int>(j.value("bufferViews", json::array()).size())) {
                    const json& bv = j["bufferViews"][bvIdx];
                    int bufIdx = bv.value("buffer", 0);
                    if (bufIdx >= 0 && bufIdx < static_cast<int>(buffers.size())) {
                        const auto& buf = buffers[bufIdx];
                        size_t off = bv.value("byteOffset", 0);
                        size_t len = bv.value("byteLength", 0);
                        if (off + len <= buf.size())
                            bytes.assign(buf.begin() + static_cast<long>(off),
                                         buf.begin() + static_cast<long>(off + len));
                    }
                }
            } else if (im.contains("uri")) {
                std::string uri = im["uri"].get<std::string>();
                if (uri.rfind("data:", 0) == 0) {
                    auto comma = uri.find("base64,");
                    if (comma != std::string::npos) bytes = base64Decode(uri.substr(comma + 7));
                } else {
                    readFileBytes(baseDir + percentDecode(uri), bytes);
                }
            }
            if (!bytes.empty()) {
                int w = 0, h = 0, comp = 0;
                unsigned char* px = stbi_load_from_memory(
                    bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp, 4);
                if (px) {
                    img.w = w;
                    img.h = h;
                    img.rgba.assign(px, px + static_cast<size_t>(w) * h * 4);
                    stbi_image_free(px);
                } else {
                    const char* why = stbi_failure_reason();
                    log::warnf("glTF: textura nao decodificada (%s)", why ? why : "?");
                }
            }
            images.push_back(std::move(img));
        }
    }

    auto glWrap = [](int w) -> int {
        if (w == 33071) return 0x812F; // CLAMP_TO_EDGE
        if (w == 33648) return 0x8370; // MIRRORED_REPEAT
        return 0x2901;                 // REPEAT
    };

    // texturas -> (imagem, amostrador)
    struct TexRef {
        int image = -1, sampler = -1;
    };
    std::vector<TexRef> textures;
    for (const auto& t : j.value("textures", json::array()))
        textures.push_back({t.value("source", -1), t.value("sampler", -1)});

    // materiais
    for (const auto& m : j.value("materials", json::array())) {
        ImportMaterial im;
        const json* pbr = nullptr;
        if (m.contains("pbrMetallicRoughness")) pbr = &m["pbrMetallicRoughness"];
        if (pbr && pbr->contains("baseColorFactor")) {
            const auto& c = (*pbr)["baseColorFactor"];
            if (c.is_array() && c.size() >= 3)
                im.baseColor = {c[0].get<float>(), c[1].get<float>(), c[2].get<float>(),
                                c.size() >= 4 ? c[3].get<float>() : 1.0f};
        }
        std::string alpha = m.value("alphaMode", std::string("OPAQUE"));
        if (alpha == "MASK" || alpha == "BLEND") im.alphaTest = true;
        if (pbr && pbr->contains("baseColorTexture")) {
            int ti = (*pbr)["baseColorTexture"].value("index", -1);
            if (ti >= 0 && ti < static_cast<int>(textures.size())) {
                const TexRef& tr = textures[ti];
                if (tr.sampler >= 0 && tr.sampler < static_cast<int>(j.value("samplers", json::array()).size())) {
                    const json& s = j["samplers"][tr.sampler];
                    im.wrapS = glWrap(s.value("wrapS", 10497));
                    im.wrapT = glWrap(s.value("wrapT", 10497));
                }
                if (tr.image >= 0 && tr.image < static_cast<int>(images.size())) {
                    im.pixels = images[tr.image].rgba;
                    im.texW = images[tr.image].w;
                    im.texH = images[tr.image].h;
                }
            }
        }
        out.mats.push_back(im);
    }
    if (out.mats.empty()) out.mats.push_back({});

    // nodes -> assa malhas no espaco do mundo
    if (!j.contains("nodes") || j["nodes"].empty()) {
        if (err) *err = "glTF sem nodes";
        return false;
    }
    const json& nodes = j["nodes"];
    bool warnedSkin = false;
    const Mat4* gWorld = nullptr; // matriz do node atual (usada por bakePrimitive)
    int depthGuard = 0;

    auto bakePrimitive = [&](const json& prim) {
        if (!gWorld) return;
        int mode = prim.value("mode", 4);
        if (mode != 4) return; // so triangulos (padrao do Blender)
        if (!prim.contains("attributes") || !prim["attributes"].contains("POSITION")) return;
        AccView pos, nrm, uv, col, idx;
        if (!getAcc(prim["attributes"]["POSITION"].get<int>(), pos, true)) return;
        getAcc(prim["attributes"].value("NORMAL", -1), nrm, false);
        getAcc(prim["attributes"].value("TEXCOORD_0", -1), uv, false);
        getAcc(prim["attributes"].value("COLOR_0", -1), col, false);
        bool hasIdx = prim.contains("indices");
        if (hasIdx && !getAcc(prim["indices"].get<int>(), idx, true)) hasIdx = false;

        int matIdx = prim.value("material", -1);
        unsigned vbase = static_cast<unsigned>(out.verts.size());
        unsigned ibase = static_cast<unsigned>(out.indices.size());

        for (int i = 0; i < pos.count; ++i) {
            const unsigned char* pp = pos.p + static_cast<size_t>(i) * pos.stride;
            Vec3 p{readCompF(pp, pos.compType, pos.norm),
                   readCompF(pp + componentSize(pos.compType), pos.compType, pos.norm),
                   readCompF(pp + 2 * componentSize(pos.compType), pos.compType, pos.norm)};
            // glTF: eixos +X direita, +Y cima, +Z frente — mesmo do motor
            Vec3 wp = transformPoint(*gWorld, p);
            Vertex v{};
            v.px = wp.x;
            v.py = wp.y;
            v.pz = wp.z;
            v.a = 1.0f;
            if (nrm.valid()) {
                const unsigned char* np = nrm.p + static_cast<size_t>(i) * nrm.stride;
                int cs = componentSize(nrm.compType);
                Vec3 n{readCompF(np, nrm.compType, nrm.norm),
                       readCompF(np + cs, nrm.compType, nrm.norm),
                       readCompF(np + 2 * cs, nrm.compType, nrm.norm)};
                Vec3 wn = transformNormal(*gWorld, n);
                v.nx = wn.x;
                v.ny = wn.y;
                v.nz = wn.z;
            }
            if (uv.valid()) {
                const unsigned char* up = uv.p + static_cast<size_t>(i) * uv.stride;
                v.u = readCompF(up, uv.compType, uv.norm);
                v.v = readCompF(up + componentSize(uv.compType), uv.compType, uv.norm);
            }
            if (col.valid()) {
                const unsigned char* cp = col.p + static_cast<size_t>(i) * col.stride;
                int cs = componentSize(col.compType);
                v.r = readCompF(cp, col.compType, col.norm);
                v.g = readCompF(cp + cs, col.compType, col.norm);
                v.b = readCompF(cp + 2 * cs, col.compType, col.norm);
                if (col.numComp >= 4) v.a = readCompF(cp + 3 * cs, col.compType, col.norm);
            } else {
                v.r = v.g = v.b = 1.0f;
            }
            out.verts.push_back(v);
        }

        if (hasIdx) {
            int cs = componentSize(idx.compType);
            for (int i = 0; i < idx.count; ++i) {
                out.indices.push_back(
                    vbase + readCompU(idx.p + static_cast<size_t>(i) * idx.stride, idx.compType));
            }
            (void)cs;
        } else {
            for (int i = 0; i < pos.count; ++i)
                out.indices.push_back(vbase + static_cast<unsigned>(i));
        }

        // normais ausentes -> calcula por face (flat)
        if (!nrm.valid()) {
            for (unsigned t = ibase; t + 2 < out.indices.size(); t += 3) {
                unsigned i0 = out.indices[t], i1 = out.indices[t + 1], i2 = out.indices[t + 2];
                Vec3 a{out.verts[i0].px, out.verts[i0].py, out.verts[i0].pz};
                Vec3 b{out.verts[i1].px, out.verts[i1].py, out.verts[i1].pz};
                Vec3 c{out.verts[i2].px, out.verts[i2].py, out.verts[i2].pz};
                Vec3 n = normalize(cross(b - a, c - a));
                for (unsigned ii : {i0, i1, i2}) {
                    out.verts[ii].nx = n.x;
                    out.verts[ii].ny = n.y;
                    out.verts[ii].nz = n.z;
                }
            }
        }

        if (out.indices.size() > ibase) {
            out.subs.push_back(
                {matIdx, ibase, static_cast<unsigned>(out.indices.size() - ibase)});
        }
    };

    // walk com transform acumulado (gWorld aponta para a matriz atual)
    std::function<void(int, const Mat4&)> walk = [&](int ni, const Mat4& parent) {
        if (ni < 0 || ni >= static_cast<int>(nodes.size()) || depthGuard > 128) return;
        ++depthGuard;
        const json& n = nodes[ni];
        Mat4 local = Mat4::identity();
        if (n.contains("matrix")) {
            const auto& m = n["matrix"];
            if (m.is_array() && m.size() == 16)
                for (int i = 0; i < 16; ++i) local.m[i] = m[i].get<float>();
        } else {
            Vec3 t{0, 0, 0}, s{1, 1, 1};
            float q[4] = {0, 0, 0, 1};
            if (n.contains("translation") && n["translation"].size() == 3) {
                t = {n["translation"][0].get<float>(), n["translation"][1].get<float>(),
                     n["translation"][2].get<float>()};
            }
            if (n.contains("scale") && n["scale"].size() == 3) {
                s = {n["scale"][0].get<float>(), n["scale"][1].get<float>(),
                     n["scale"][2].get<float>()};
            }
            if (n.contains("rotation") && n["rotation"].size() == 4) {
                q[0] = n["rotation"][0].get<float>();
                q[1] = n["rotation"][1].get<float>();
                q[2] = n["rotation"][2].get<float>();
                q[3] = n["rotation"][3].get<float>();
            }
            local = Mat4::translate(t) * quatToMat4(q[0], q[1], q[2], q[3]) * Mat4::scale(s);
        }
        Mat4 world = parent * local;
        if (n.contains("mesh")) {
            if (n.contains("skin") && !warnedSkin) {
                log::warnf("glTF: mesh com osso (skin) importada na pose de repouso");
                warnedSkin = true;
            }
            const json& meshes = j.value("meshes", json::array());
            int mi = n["mesh"].get<int>();
            if (mi >= 0 && mi < static_cast<int>(meshes.size())) {
                gWorld = &world;
                for (const auto& prim : meshes[mi].value("primitives", json::array()))
                    bakePrimitive(prim);
                gWorld = nullptr;
            }
        }
        if (n.contains("children"))
            for (const auto& c : n["children"]) walk(c.get<int>(), world);
        --depthGuard;
    };

    Mat4 id = Mat4::identity();
    bool any = false;
    if (j.contains("scenes") && !j["scenes"].empty()) {
        int si = j.value("scene", 0);
        if (si < 0 || si >= static_cast<int>(j["scenes"].size())) si = 0;
        for (const auto& r : j["scenes"][si].value("nodes", json::array())) {
            walk(r.get<int>(), id);
            any = true;
        }
    }
    if (!any) {
        for (int i = 0; i < static_cast<int>(nodes.size()); ++i) {
            walk(i, id);
            any = true;
        }
    }
    if (out.indices.empty()) {
        if (err) *err = "glTF sem triangulos (modo de malha nao suportado)";
        return false;
    }
    out.triangleCount = static_cast<int>(out.indices.size() / 3);
    return true;
}

} // namespace

// ------------------------------------------------------------------- interface

bool importModel(const std::string& path, ImportedModel& out, std::string* err) {
    std::string ext = lowerExt(path);
    bool ok = false;
    if (ext == ".obj") {
        ok = importObj(path, out, err);
    } else if (ext == ".gltf" || ext == ".glb") {
        ok = importGltf(path, out, err);
    } else {
        if (err) *err = "formato nao suportado: " + ext + " (use .obj, .gltf ou .glb)";
        return false;
    }
    if (ok) {
        for (auto& m : out.mats)
            if (m.pixels.empty()) m.texW = m.texH = 0;
    }
    return ok;
}

bool isModelFile(const std::string& filename) {
    std::string e = lowerExt(filename);
    return e == ".obj" || e == ".gltf" || e == ".glb";
}

} // namespace lior
