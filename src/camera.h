#pragma once
// Camera livre em primeira pessoa (editor) e camera de jogo
#include "math.h"

namespace lior {

struct Camera {
    Vec3 pos{0.0f, 2.0f, 7.0f};
    float yaw = -PI * 0.5f; // -90 graus: olhando para -Z
    float pitch = -0.16f;
    float fovDeg = 60.0f;
    float nearZ = 0.05f;
    float farZ = 500.0f;
    float moveSpeed = 5.0f;
    float lookSensitivity = 0.0035f;

    Vec3 forward() const {
        return {std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw)};
    }
    Vec3 right() const { return normalize(cross(forward(), Vec3{0, 1, 0})); }
    Mat4 view() const { return Mat4::lookAt(pos, pos + forward(), Vec3{0, 1, 0}); }
    Mat4 proj(float aspect) const {
        return Mat4::perspective(radians(fovDeg), aspect, nearZ, farZ);
    }

    void look(float dx, float dy) {
        yaw += dx * lookSensitivity;
        pitch -= dy * lookSensitivity;
        pitch = clampf(pitch, -1.55f, 1.55f);
    }
    // local.x = direita(+), local.y = cima(+), local.z = frente(+)
    void move(Vec3 local, float dt, float speedMul = 1.0f) {
        Vec3 f = forward();
        Vec3 r = right();
        Vec3 dir = f * local.z + r * local.x + Vec3{0, 1, 0} * local.y;
        pos = pos + dir * (dt * moveSpeed * speedMul);
    }
};

} // namespace lior
