#pragma once
// Biblioteca de malhas 3D importadas (OBJ/glTF/GLB) — fica na GPU, pronta para desenhar.
#include <string>
#include <vector>

#include "math.h"
#include "mesh.h"

namespace lior {

struct GpuMaterial {
    Vec4 baseColor{1, 1, 1, 1};
    bool alphaTest = false;
    int wrapS = 0x2901;
    int wrapT = 0x2901;
    gl::GLuint texture = 0; // 0 = sem textura
};

struct GpuSubMesh {
    int material = 0;
    unsigned indexStart = 0;
    unsigned indexCount = 0;
};

struct MeshAsset {
    std::string name; // nome do arquivo (ex.: "crate_intact_v01.glb")
    std::string path;
    Mesh mesh;
    std::vector<GpuSubMesh> subs;
    std::vector<GpuMaterial> mats;
    int triangles = 0;
    Vec3 bmin{-0.5f, -0.5f, -0.5f}; // limites locais (para selecao/clique)
    Vec3 bmax{0.5f, 0.5f, 0.5f};
};

std::vector<MeshAsset>& meshAssets();

// indice da malha pelo nome de arquivo, ou -1
int meshAssetByName(const std::string& name);

// Carrega modelo do disco para a GPU. Retorna o indice ou -1 (err recebe motivo).
int loadMeshAsset(const std::string& path, std::string* err);

// Carrega todos os .obj/.gltf/.glb de uma pasta (usado na inicializacao).
void loadMeshAssetsFromDir(const std::string& dir);

// Libera tudo (chamar antes de destruir o contexto OpenGL).
void clearMeshAssets();

} // namespace lior
