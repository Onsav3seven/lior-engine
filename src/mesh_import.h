#pragma once
// Importador de modelos 3D — OBJ, glTF (.gltf) e GLB.
// Mesmos formatos do Godot; exportaveis do Blender com um clique.
#include <string>
#include <vector>

#include "math.h"
#include "mesh.h"

namespace lior {

struct ImportMaterial {
    Vec4 baseColor{1, 1, 1, 1};
    bool alphaTest = false;   // descarta pixels transparentes (folhagem, recortes)
    int wrapS = 0x2901;       // GL_REPEAT
    int wrapT = 0x2901;
    std::vector<unsigned char> pixels; // RGBA8 decodificado (opcional)
    int texW = 0, texH = 0;
};

struct ImportSubMesh {
    int material = 0;         // indice em ImportedModel::mats (-1 = padrao)
    unsigned indexStart = 0;
    unsigned indexCount = 0;
};

struct ImportedModel {
    std::vector<Vertex> verts;
    std::vector<unsigned> indices;
    std::vector<ImportSubMesh> subs;
    std::vector<ImportMaterial> mats;
    int triangleCount = 0;
};

// Carrega .obj/.gltf/.glb (descobre pelo sufixo do arquivo).
bool importModel(const std::string& path, ImportedModel& out, std::string* err);

// true para .obj, .gltf, .glb (qualquer caixa)
bool isModelFile(const std::string& filename);

} // namespace lior
