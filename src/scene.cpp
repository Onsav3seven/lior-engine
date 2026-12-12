#include "scene.h"

#include <cctype>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include <nlohmann/json.hpp>

#include "assets.h"
#include "log.h"

namespace lior {

using json = nlohmann::json;

std::string stripJsonFences(const std::string& text) {
    std::string s = text;
    auto start = s.find("```");
    if (start != std::string::npos) {
        auto nl = s.find('\n', start);
        std::string lang = s.substr(start + 3, nl == std::string::npos ? std::string::npos
                                                                      : nl - start - 3);
        for (char& c : lang) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        if (lang.find("json") != std::string::npos || lang.empty()) {
            std::string body = (nl == std::string::npos) ? std::string() : s.substr(nl + 1);
            auto end = body.rfind("```");
            if (end != std::string::npos) body = body.substr(0, end);
            s = body;
        } else {
            auto end = s.rfind("```");
            if (end != std::string::npos && end > start + 3) {
                auto bodyStart = s.find('\n', start);
                if (bodyStart != std::string::npos) {
                    s = s.substr(bodyStart + 1, end - bodyStart - 1);
                }
            }
        }
    }
    // Acha o primeiro { e o ultimo } (tolera texto ao redor)
    auto b = s.find('{');
    auto e = s.rfind('}');
    if (b != std::string::npos && e != std::string::npos && e > b) s = s.substr(b, e - b + 1);
    return s;
}

void Scene::resetDefault() {
    entities.clear();
    selected = -1;

    // Chao
    Entity floor;
    floor.name = "Chao";
    floor.type = EntityType::Plane;
    floor.pos = {0, 0, 0};
    floor.scl = {40, 1, 40};
    floor.color = {0.30f, 0.33f, 0.42f, 1.0f};
    entities.push_back(floor);

    // Caixas coletaveis em circulo (usa o modelo .glb do Blender se disponivel)
    int crate = meshAssetByName("crate_intact_v01.glb");
    const int kCrates = 6;
    for (int i = 0; i < kCrates; ++i) {
        float a = PI * 0.5f + (static_cast<float>(i) / kCrates) * 2.0f * PI;
        Entity e;
        char nm[32];
        snprintf(nm, sizeof(nm), "Caixa %d", i + 1);
        e.name = nm;
        e.pos = {std::cos(a) * 5.0f, 0.55f, std::sin(a) * 5.0f};
        e.spin = true;
        e.spinSpeed = 45.0f;
        e.collectible = true;
        if (crate >= 0) {
            e.type = EntityType::Mesh;
            e.meshId = crate;
            e.meshName = "crate_intact_v01.glb";
        } else {
            e.type = EntityType::Cube;
            e.scl = {0.7f, 0.7f, 0.7f};
            e.color = {0.95f, 0.78f, 0.20f, 1.0f};
        }
        entities.push_back(e);
    }

    // Decore com outros modelos Blender
    int barrel = meshAssetByName("barrel_intact_v01.glb");
    if (barrel >= 0) {
        Entity b;
        b.name = "Barril";
        b.type = EntityType::Mesh;
        b.meshId = barrel;
        b.meshName = "barrel_intact_v01.glb";
        b.pos = {3.4f, 0.55f, -3.2f};
        b.rot = {0, 30, 0};
        entities.push_back(b);
    }
    int logo = meshAssetByName("Blender.glb");
    if (logo >= 0) {
        Entity l;
        l.name = "Logo Blender";
        l.type = EntityType::Mesh;
        l.meshId = logo;
        l.meshName = "Blender.glb";
        l.pos = {-4.5f, 0.5f, 2.0f};
        l.rot = {0, 45, 0};
        entities.push_back(l);
    }

    log::infof("Cena demo: %d entidades — aperte Jogar e colete as caixas!",
               static_cast<int>(entities.size()));
}

Entity& Scene::add(Entity e) {
    if (e.name.empty()) e.name = "Entidade";
    entities.push_back(std::move(e));
    selected = static_cast<int>(entities.size()) - 1;
    return entities.back();
}

void Scene::removeSelected() {
    if (selected < 0 || selected >= static_cast<int>(entities.size())) return;
    log::infof("Removido: %s", entities[selected].name.c_str());
    entities.erase(entities.begin() + selected);
    if (selected >= static_cast<int>(entities.size()))
        selected = static_cast<int>(entities.size()) - 1;
}

void Scene::duplicateSelected() {
    if (selected < 0 || selected >= static_cast<int>(entities.size())) return;
    Entity copy = entities[selected];
    copy.name += " (copia)";
    copy.pos.x += 1.5f;
    if (copy.type == EntityType::Camera) copy.isGameCamera = false; // so uma camera do jogo
    add(std::move(copy));
    log::infof("Duplicada entidade");
}

std::string Scene::toJson() const {
    json j;
    json arr = json::array();
    for (const auto& e : entities) {
        json item;
        item["name"] = e.name;
        item["type"] = e.type == EntityType::Plane   ? "plane"
                       : e.type == EntityType::Mesh  ? "mesh"
                       : e.type == EntityType::Camera ? "camera"
                                                     : "cube";
        item["position"] = {e.pos.x, e.pos.y, e.pos.z};
        item["rotation"] = {e.rot.x, e.rot.y, e.rot.z};
        item["scale"] = {e.scl.x, e.scl.y, e.scl.z};
        item["color"] = {e.color.x, e.color.y, e.color.z, e.color.w};
        item["spin"] = e.spin;
        item["spinSpeed"] = e.spinSpeed;
        if (e.type == EntityType::Mesh) item["mesh"] = e.meshName;
        if (e.type == EntityType::Camera) {
            item["fov"] = e.fov;
            item["gameCamera"] = e.isGameCamera;
            item["freeCam"] = e.freeCam;
        }
        if (e.collectible) item["collectible"] = true;
        if (!e.script.empty()) item["script"] = e.script;
        arr.push_back(item);
    }
    j["entities"] = arr;
    return j.dump();
}

static bool readVec3(const json& j, Vec3& out) {
    if (!j.is_array() || j.size() < 3) return false;
    out = {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
    return true;
}

bool Scene::fromJson(const std::string& text, std::string* err) {
    try {
        json j = json::parse(stripJsonFences(text));
        if (!j.is_array() && (!j.is_object() || !j.contains("entities"))) {
            if (err) *err = "JSON sem a lista 'entities'";
            return false;
        }
        const json& arr = j.is_array() ? j : j.at("entities");
        if (!arr.is_array()) {
            if (err) *err = "JSON sem a lista 'entities'";
            return false;
        }
        std::vector<Entity> fresh;
        fresh.reserve(arr.size());
        for (const auto& item : arr) {
            Entity e;
            e.name = item.value("name", std::string("Entidade"));
            std::string type = item.value("type", std::string("cube"));
            e.type = type == "plane" ? EntityType::Plane
                     : type == "mesh" ? EntityType::Mesh
                     : type == "camera" ? EntityType::Camera
                                      : EntityType::Cube;
            if (item.contains("position")) readVec3(item["position"], e.pos);
            if (item.contains("rotation")) readVec3(item["rotation"], e.rot);
            if (item.contains("scale")) readVec3(item["scale"], e.scl);
            if (item.contains("color") && item["color"].is_array() && item["color"].size() >= 3) {
                e.color = {item["color"][0].get<float>(), item["color"][1].get<float>(),
                           item["color"][2].get<float>(),
                           item["color"].size() >= 4 ? item["color"][3].get<float>() : 1.0f};
            }
            e.spin = item.value("spin", false);
            e.spinSpeed = item.value("spinSpeed", 60.0f);
            e.meshName = item.value("mesh", std::string());
            if (e.type == EntityType::Mesh) e.meshId = meshAssetByName(e.meshName);
            e.collectible = item.value("collectible", false);
            e.fov = item.value("fov", 60.0f);
            e.isGameCamera = item.value("gameCamera", false);
            e.freeCam = item.value("freeCam", true);
            e.script = item.value("script", std::string());
            fresh.push_back(std::move(e));
        }
        entities = std::move(fresh);
        selected = entities.empty() ? -1 : 0;
        log::infof("Cena carregada: %d entidades", static_cast<int>(entities.size()));
        return true;
    } catch (const std::exception& ex) {
        if (err) *err = ex.what();
        return false;
    }
}

void Scene::updatePlay(float dt) {
    for (auto& e : entities) {
        if (e.spin) {
            e.rot.y = std::fmod(e.rot.y + e.spinSpeed * dt, 360.0f);
        }
    }
}

std::optional<SceneHit> Scene::raycast(Vec3 origin, Vec3 direction, float maxDistance) const {
    const float speed = length(direction);
    if (!std::isfinite(speed) || speed < 1e-6f || !std::isfinite(maxDistance) || maxDistance <= 0 ||
        !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z))
        return std::nullopt;
    direction = direction * (1.0f / speed);
    std::optional<SceneHit> closest;
    for (int index = 0; index < static_cast<int>(entities.size()); ++index) {
        const Entity& entity = entities[index];
        if (entity.type == EntityType::Camera) continue;
        Vec3 lower{-1, -1, -1};
        Vec3 upper{1, 1, 1};
        if (entity.type == EntityType::Plane) {
            lower = {-0.5f, -0.001f, -0.5f};
            upper = {0.5f, 0.001f, 0.5f};
        } else if (entity.type == EntityType::Mesh && entity.meshId >= 0 &&
                   entity.meshId < static_cast<int>(meshAssets().size())) {
            lower = meshAssets()[entity.meshId].bmin;
            upper = meshAssets()[entity.meshId].bmax;
        }

        const std::array<float, 3> lo{lower.x, lower.y, lower.z};
        const std::array<float, 3> hi{upper.x, upper.y, upper.z};
        const Mat4 transform = composeTransform(entity.pos, entity.rot, entity.scl);
        const Vec3 offset = origin - entity.pos;
        float enter = 0.0f;
        float exit = closest ? closest->distance : maxDistance;
        bool intersects = true;
        for (int axis = 0; axis < 3; ++axis) {
            const int column = axis * 4;
            const Vec3 basis{transform.m[column], transform.m[column + 1], transform.m[column + 2]};
            const float squared = dot(basis, basis);
            if (!std::isfinite(squared) || squared < 1e-12f) {
                intersects = false;
                break;
            }
            const float localOrigin = dot(offset, basis) / squared;
            const float localDir = dot(direction, basis) / squared;
            if (std::fabs(localDir) < 1e-8f) {
                if (localOrigin < lo[axis] || localOrigin > hi[axis]) intersects = false;
            } else {
                const float a = (lo[axis] - localOrigin) / localDir;
                const float b = (hi[axis] - localOrigin) / localDir;
                enter = std::max(enter, std::min(a, b));
                exit = std::min(exit, std::max(a, b));
                if (enter > exit) intersects = false;
            }
            if (!intersects) break;
        }
        if (intersects && (!closest || enter < closest->distance))
            closest = SceneHit{index, enter, origin + direction * enter};
    }
    return closest;
}

} // namespace lior
