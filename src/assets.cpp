#include "assets.h"

#include <windows.h>

#include "log.h"
#include "mesh_import.h"

namespace lior {

std::vector<MeshAsset>& meshAssets() {
    static std::vector<MeshAsset> v;
    return v;
}

int meshAssetByName(const std::string& name) {
    auto& v = meshAssets();
    for (int i = 0; i < static_cast<int>(v.size()); ++i)
        if (v[i].name == name) return i;
    return -1;
}

int loadMeshAsset(const std::string& path, std::string* err) {
    std::string name = path;
    auto slash = name.find_last_of("\\/");
    if (slash != std::string::npos) name = name.substr(slash + 1);

    int existing = meshAssetByName(name);
    if (existing >= 0) return existing;

    ImportedModel im;
    if (!importModel(path, im, err)) return -1;

    MeshAsset asset;
    asset.name = name;
    asset.path = path;
    asset.triangles = im.triangleCount;
    if (!im.verts.empty()) {
        asset.bmin = {im.verts[0].px, im.verts[0].py, im.verts[0].pz};
        asset.bmax = asset.bmin;
        for (const auto& v : im.verts) {
            if (v.px < asset.bmin.x) asset.bmin.x = v.px;
            if (v.py < asset.bmin.y) asset.bmin.y = v.py;
            if (v.pz < asset.bmin.z) asset.bmin.z = v.pz;
            if (v.px > asset.bmax.x) asset.bmax.x = v.px;
            if (v.py > asset.bmax.y) asset.bmax.y = v.py;
            if (v.pz > asset.bmax.z) asset.bmax.z = v.pz;
        }
    }
    asset.mesh.create(im.verts, im.indices, gl::TRIANGLES);
    for (const auto& sub : im.subs)
        asset.subs.push_back({sub.material, sub.indexStart, sub.indexCount});
    for (const auto& m : im.mats) {
        GpuMaterial gm;
        gm.baseColor = m.baseColor;
        gm.alphaTest = m.alphaTest;
        gm.wrapS = m.wrapS;
        gm.wrapT = m.wrapT;
        if (!m.pixels.empty() && m.texW > 0 && m.texH > 0) {
            gl::GLuint tex = 0;
            gl::GenTextures(1, &tex);
            gl::BindTexture(gl::TEXTURE_2D, tex);
            gl::PixelStorei(gl::UNPACK_ALIGNMENT, 1);
            gl::TexImage2D(gl::TEXTURE_2D, 0, gl::RGBA8, m.texW, m.texH, 0, gl::RGBA,
                           gl::UNSIGNED_BYTE, m.pixels.data());
            gl::PixelStorei(gl::UNPACK_ALIGNMENT, 4);
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_S, gm.wrapS);
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_T, gm.wrapT);
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, 0x2703); // LINEAR_MIPMAP_LINEAR
            gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::LINEAR);
            gl::GenerateMipmap(gl::TEXTURE_2D);
            gm.texture = tex;
        }
        asset.mats.push_back(gm);
    }
    if (asset.mats.empty()) asset.mats.push_back({});
    if (asset.subs.empty() && asset.triangles > 0)
        asset.subs.push_back({0, 0, static_cast<unsigned>(im.indices.size())});

    meshAssets().push_back(std::move(asset));
    log::infof("Modelo carregado: %s (%d triangulos, %d materiais)", name.c_str(),
               im.triangleCount, static_cast<int>(im.mats.size()));
    return static_cast<int>(meshAssets().size()) - 1;
}

void loadMeshAssetsFromDir(const std::string& dir) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    std::vector<std::string> files;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && isModelFile(fd.cFileName))
            files.push_back(fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    for (const auto& f : files) {
        std::string err;
        if (loadMeshAsset(dir + "\\" + f, &err) < 0)
            log::warnf("Falha ao importar %s: %s", f.c_str(), err.c_str());
    }
}

void clearMeshAssets() {
    for (auto& a : meshAssets()) {
        a.mesh.destroy();
        for (auto& m : a.mats)
            if (m.texture) gl::DeleteTextures(1, &m.texture);
    }
    meshAssets().clear();
}

} // namespace lior
