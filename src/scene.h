#pragma once
// Entidades e cena — serializacao em JSON (mesmo formato que a IA gera)
#include <string>
#include <optional>
#include <vector>

#include "math.h"

namespace lior {

enum class EntityType { Cube = 0, Plane = 1, Mesh = 2, Camera = 3 };

struct Entity {
    std::string name = "Entidade";
    EntityType type = EntityType::Cube;
    Vec3 pos{0, 0, 0};
    Vec3 rot{0, 0, 0}; // graus (para Camera: rot.x = pitch, rot.y = yaw)
    Vec3 scl{1, 1, 1};
    Vec4 color{1, 1, 1, 1};
    bool spin = false;        // gira durante o Play
    float spinSpeed = 60.0f; // graus por segundo em Y
    // malha importada (tipo Mesh)
    int meshId = -1;
    std::string meshName;     // nome do arquivo (para salvar/carregar)
    bool collectible = false; // pode ser coletada durante o Play
    // camera (tipo Camera)
    float fov = 60.0f;        // campo de visao em graus
    bool isGameCamera = false; // usada como camera do jogo no Play
    bool freeCam = true;       // livre: WASD/olhar a partir dela no Play
    // script Lua executado durante o Play (arquivo em scripts/)
    std::string script;
};

struct SceneHit {
    int entityIndex;
    float distance;
    Vec3 position;
};

class Scene {
public:
    std::vector<Entity> entities;
    int selected = -1;

    void resetDefault(); // cena inicial: um cubo girando sobre a grade
    Entity& add(Entity e);
    void removeSelected();
    void duplicateSelected();

    std::string toJson() const;
    bool fromJson(const std::string& text, std::string* err);
    std::optional<SceneHit> raycast(Vec3 origin, Vec3 direction, float maxDistance) const;

    void updatePlay(float dt);
};

// Remove cercas ```json ... ``` que modelos costumam devolver
std::string stripJsonFences(const std::string& text);

} // namespace lior
