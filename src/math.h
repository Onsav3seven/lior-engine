#pragma once
// Lior Engine — matemática 3D própria (vetores, matrizes, projeção)
#include <cmath>

namespace lior {

constexpr float PI = 3.14159265358979323846f;
inline float radians(float deg) { return deg * (PI / 180.0f); }
inline float degrees(float rad) { return rad * (180.0f / PI); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct Vec2 { float x = 0, y = 0; };
struct Vec3 { float x = 0, y = 0, z = 0; };
struct Vec4 { float x = 0, y = 0, z = 0, w = 0; };

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, Vec3 a) { return a * s; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) {
    float l = length(v);
    return l > 1e-6f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 0};
}

// Matriz 4x4 em ordem de colunas (convencao OpenGL). Indice: m[coluna * 4 + linha]
struct Mat4 {
    float m[16] = {};

    static Mat4 identity() {
        Mat4 r;
        r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
        return r;
    }
    static Mat4 translate(Vec3 t) {
        Mat4 r = identity();
        r.m[12] = t.x;
        r.m[13] = t.y;
        r.m[14] = t.z;
        return r;
    }
    static Mat4 scale(Vec3 s) {
        Mat4 r;
        r.m[0] = s.x;
        r.m[5] = s.y;
        r.m[10] = s.z;
        r.m[15] = 1.0f;
        return r;
    }
    static Mat4 rotateX(float a) {
        Mat4 r = identity();
        float c = std::cos(a), s = std::sin(a);
        r.m[5] = c;
        r.m[6] = s;
        r.m[9] = -s;
        r.m[10] = c;
        return r;
    }
    static Mat4 rotateY(float a) {
        Mat4 r = identity();
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;
        r.m[2] = -s;
        r.m[8] = s;
        r.m[10] = c;
        return r;
    }
    static Mat4 rotateZ(float a) {
        Mat4 r = identity();
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }
    // Projecao em perspectiva (FOV vertical em radianos)
    static Mat4 perspective(float fovyRad, float aspect, float znear, float zfar) {
        Mat4 r;
        float f = 1.0f / std::tan(fovyRad * 0.5f);
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = (zfar + znear) / (znear - zfar);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * zfar * znear) / (znear - zfar);
        return r;
    }
    static Mat4 lookAt(Vec3 eye, Vec3 center, Vec3 up) {
        Vec3 f = normalize(center - eye);
        Vec3 s = normalize(cross(f, up));
        Vec3 u = cross(s, f);
        Mat4 r = identity();
        r.m[0] = s.x; r.m[1] = u.x; r.m[2]  = -f.x;
        r.m[4] = s.y; r.m[5] = u.y; r.m[6]  = -f.y;
        r.m[8] = s.z; r.m[9] = u.z; r.m[10] = -f.z;
        r.m[12] = -dot(s, eye);
        r.m[13] = -dot(u, eye);
        r.m[14] = dot(f, eye);
        return r;
    }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            r.m[col * 4 + row] = sum;
        }
    }
    return r;
}

// Ordem: Posicao * RotY * RotX * RotZ * Escala
inline Mat4 composeTransform(Vec3 pos, Vec3 rotDeg, Vec3 scl) {
    Mat4 t = Mat4::translate(pos);
    Mat4 rx = Mat4::rotateX(radians(rotDeg.x));
    Mat4 ry = Mat4::rotateY(radians(rotDeg.y));
    Mat4 rz = Mat4::rotateZ(radians(rotDeg.z));
    Mat4 s = Mat4::scale(scl);
    return t * ry * rx * rz * s;
}

// --- eixos do gizmo de transformacao (0 = X, 1 = Y, 2 = Z) ---
inline Vec3 axisDir(int a) {
    return a == 0 ? Vec3{1, 0, 0} : a == 1 ? Vec3{0, 1, 0} : Vec3{0, 0, 1};
}
// base ortonormal do plano do anel de rotacao do eixo dado
inline void axisBasis(int a, Vec3& u, Vec3& v) {
    if (a == 0) {
        u = {0, 1, 0};
        v = {0, 0, 1};
    } else if (a == 1) {
        u = {0, 0, 1};
        v = {1, 0, 0};
    } else {
        u = {1, 0, 0};
        v = {0, 1, 0};
    }
}

} // namespace lior
