#include "renderer.h"

#include "assets.h"
#include "log.h"

namespace lior {

using namespace gl;

static const char* kVertexShader = R"glsl(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aUV;
uniform mat4 uMVP;
uniform mat4 uModel;
out vec3 vNormal;
out vec4 vColor;
out vec2 vUV;
void main() {
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
    vColor = aColor;
    vUV = aUV;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)glsl";

static const char* kFragmentShader = R"glsl(
#version 330 core
in vec3 vNormal;
in vec4 vColor;
in vec2 vUV;
uniform vec4 uTint;
uniform float uLightOn;
uniform vec3 uLightDir;
uniform sampler2D uTex;
uniform int uHasTex;
uniform int uAlphaTest;
uniform int uArenaView;
out vec4 fragColor;
void main() {
    float len = length(vNormal);
    vec3 n = len > 0.001 ? vNormal / len : vec3(0.0, 1.0, 0.0);
    vec3 vertexColor = uArenaView == 1 ? vec3(1.0) : vColor.rgb;
    vec4 base = vec4(vertexColor * uTint.rgb, 1.0);
    if (uHasTex == 1) {
        vec4 t = texture(uTex, vUV);
        if (uAlphaTest == 1 && t.a < 0.5) discard;
        base.rgb *= t.rgb;
    }
    float d = max(dot(n, normalize(-uLightDir)), 0.0);
    float ambient = uArenaView == 1 ? 0.56 : 0.36;
    float light = mix(1.0, ambient + (1.0 - ambient) * d, uLightOn);
    fragColor = vec4(base.rgb * light, 1.0);
}
)glsl";

bool Renderer::init() {
    if (!lit.compile(kVertexShader, kFragmentShader)) {
        log::errorf("Renderer: shader principal falhou");
        return false;
    }
    cube = makeCubeMesh();
    plane = makePlaneMesh();
    grid = makeGridMesh();
    log::infof("Renderer: malhas prontas (cubo, plano, grade)");
    return true;
}

void Renderer::shutdown() {
    cube.destroy();
    plane.destroy();
    grid.destroy();
    lit.destroy();
    if (fbo) gl::DeleteFramebuffers(1, &fbo);
    if (fboTex) gl::DeleteTextures(1, &fboTex);
    if (depthRbo) gl::DeleteRenderbuffers(1, &depthRbo);
    fbo = fboTex = depthRbo = 0;
}

void Renderer::resize(int w, int h) {
    if (fboW == w && fboH == h) return;
    fboW = w;
    fboH = h;
    if (fboTex) gl::DeleteTextures(1, &fboTex);
    if (depthRbo) gl::DeleteRenderbuffers(1, &depthRbo);
    if (fbo) gl::DeleteFramebuffers(1, &fbo);

    gl::GenTextures(1, &fboTex);
    gl::BindTexture(TEXTURE_2D, fboTex);
    gl::TexImage2D(TEXTURE_2D, 0, RGBA8, w, h, 0, RGBA, UNSIGNED_BYTE, nullptr);
    gl::TexParameteri(TEXTURE_2D, TEXTURE_MIN_FILTER, LINEAR);
    gl::TexParameteri(TEXTURE_2D, TEXTURE_MAG_FILTER, LINEAR);
    gl::TexParameteri(TEXTURE_2D, TEXTURE_WRAP_S, CLAMP_TO_EDGE);
    gl::TexParameteri(TEXTURE_2D, TEXTURE_WRAP_T, CLAMP_TO_EDGE);

    gl::GenRenderbuffers(1, &depthRbo);
    gl::BindRenderbuffer(RENDERBUFFER, depthRbo);
    gl::RenderbufferStorage(RENDERBUFFER, DEPTH_COMPONENT24, w, h);

    gl::GenFramebuffers(1, &fbo);
    gl::BindFramebuffer(FRAMEBUFFER, fbo);
    gl::FramebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT0, TEXTURE_2D, fboTex, 0);
    gl::FramebufferRenderbuffer(FRAMEBUFFER, DEPTH_ATTACHMENT, RENDERBUFFER, depthRbo);
    GLenum status = gl::CheckFramebufferStatus(FRAMEBUFFER);
    if (status != FRAMEBUFFER_COMPLETE)
        log::errorf("Framebuffer incompleto: 0x%X", static_cast<unsigned>(status));
    gl::BindFramebuffer(FRAMEBUFFER, 0);
}

void Renderer::render(const Scene& scene, const Camera& cam, int viewW, int viewH, int ssaa,
                      bool showGrid, int selectedEntity, int gizmoMode, int gizmoHot,
                      bool arenaView) {
    if (viewW < 16 || viewH < 16) return;
    if (ssaa < 1) ssaa = 1;
    if (ssaa > 2) ssaa = 2;
    resize(viewW * ssaa, viewH * ssaa);

    gl::BindFramebuffer(FRAMEBUFFER, fbo);
    gl::Viewport(0, 0, fboW, fboH);
    gl::ClearColor(0.075f, 0.090f, 0.135f, 1.0f);
    gl::Clear(COLOR_BUFFER_BIT | DEPTH_BUFFER_BIT);
    gl::Enable(DEPTH_TEST);
    gl::DepthFunc(LEQUAL);
    gl::DepthMask(TRUE_);

    lit.use();
    lit.setInt("uArenaView", arenaView ? 1 : 0);
    lit.setVec3("uLightDir", normalize(Vec3{0.45f, -1.0f, -0.35f}));
    float aspect = static_cast<float>(viewW) / static_cast<float>(viewH);
    Mat4 proj = cam.proj(aspect);
    Mat4 view = cam.view();
    drawCalls = 0;

    if (showGrid) {
        Mat4 model = Mat4::translate(Vec3{0.0f, 0.005f, 0.0f});
        lit.setMat4("uMVP", proj * view * model);
        lit.setMat4("uModel", model);
        lit.setFloat("uLightOn", 0.0f);
        lit.setVec4("uTint", Vec4{1, 1, 1, 1});
        grid.draw();
        ++drawCalls;
    }

    for (const auto& e : scene.entities) {
        if (e.type == EntityType::Camera) {
            if (arenaView) continue;
            // icone de camera: corpo + lente apontando para a direita do olhar
            float yaw = radians(e.rot.y);
            float pitch = radians(e.rot.x);
            Vec3 fwd{std::cos(pitch) * std::cos(yaw), std::sin(pitch),
                     std::cos(pitch) * std::sin(yaw)};
            Vec3 s = e.scl;
            float sc = (s.x + s.y + s.z) / 3.0f;
            Vec4 col = e.isGameCamera ? Vec4{1.0f, 0.85f, 0.25f, 1.0f} : e.color;
            lit.setFloat("uLightOn", 0.0f);
            lit.setInt("uHasTex", 0);
            lit.setInt("uAlphaTest", 0);
            lit.setVec4("uTint", col);
            Mat4 body =
                composeTransform(e.pos, e.rot, Vec3{0.16f * s.x, 0.12f * s.y, 0.16f * s.z});
            lit.setMat4("uModel", body);
            lit.setMat4("uMVP", proj * view * body);
            cube.draw();
            ++drawCalls;
            Mat4 lens = composeTransform(e.pos + fwd * (0.14f * sc), e.rot,
                                         Vec3{0.09f * s.x, 0.09f * s.y, 0.16f * s.z});
            lit.setMat4("uModel", lens);
            lit.setMat4("uMVP", proj * view * lens);
            cube.draw();
            ++drawCalls;
            continue;
        }
        Mat4 model = composeTransform(e.pos, e.rot, e.scl);
        lit.setMat4("uMVP", proj * view * model);
        lit.setMat4("uModel", model);
        lit.setFloat("uLightOn", 1.0f);

        bool drewMesh = false;
        if (e.type == EntityType::Mesh && e.meshId >= 0 &&
            e.meshId < static_cast<int>(meshAssets().size())) {
            const MeshAsset& asset = meshAssets()[e.meshId];
            if (asset.mesh.vao) {
                drewMesh = true;
                gl::ActiveTexture(TEXTURE0);
                for (const auto& sub : asset.subs) {
                    const GpuMaterial& mat =
                        (sub.material >= 0 && sub.material < static_cast<int>(asset.mats.size()))
                            ? asset.mats[sub.material]
                            : GpuMaterial{};
                    gl::BindTexture(TEXTURE_2D, mat.texture);
                    lit.setInt("uHasTex", mat.texture ? 1 : 0);
                    lit.setInt("uTex", 0);
                    lit.setInt("uAlphaTest", mat.alphaTest ? 1 : 0);
                    lit.setVec4("uTint", Vec4{e.color.x * mat.baseColor.x,
                                              e.color.y * mat.baseColor.y,
                                              e.color.z * mat.baseColor.z, 1.0f});
                    asset.mesh.drawRange(static_cast<gl::GLsizei>(sub.indexStart),
                                         static_cast<gl::GLsizei>(sub.indexCount));
                    ++drawCalls;
                }
                lit.setInt("uHasTex", 0);
                lit.setInt("uAlphaTest", 0);
                gl::BindTexture(TEXTURE_2D, 0);
            }
        }
        if (!drewMesh) {
            lit.setVec4("uTint", e.color);
            if (e.type == EntityType::Plane)
                plane.draw();
            else
                cube.draw();
            ++drawCalls;
        }
    }

    // --- gizmo de transformacao da entidade selecionada (modo editor) ---
    if (selectedEntity >= 0 && selectedEntity < static_cast<int>(scene.entities.size())) {
        const Entity& se = scene.entities[selectedEntity];
        float gs = length(cam.pos - se.pos) * 0.11f; // tamanho constante na tela
        if (gs < 0.02f) gs = 0.02f;
        float th = gs * 0.055f;
        lit.setFloat("uLightOn", 0.0f);
        lit.setInt("uHasTex", 0);
        lit.setInt("uAlphaTest", 0);

        auto box = [&](Vec3 pos, Vec3 scl, Vec4 col) {
            Mat4 m = Mat4::translate(pos) * Mat4::scale(scl);
            lit.setMat4("uModel", m);
            lit.setMat4("uMVP", proj * view * m);
            lit.setVec4("uTint", col);
            cube.draw();
            ++drawCalls;
        };

        Vec4 cols[3] = {{0.93f, 0.28f, 0.28f, 1.0f},
                        {0.35f, 0.85f, 0.35f, 1.0f},
                        {0.32f, 0.55f, 0.96f, 1.0f}};
        const Vec4 hotCol{1.0f, 0.85f, 0.15f, 1.0f};

        if (gizmoMode == 1) {
            // rotacao: 3 aneis de "contas" ao redor da entidade
            const int seg = 26;
            for (int axis = 0; axis < 3; ++axis) {
                Vec3 u, v;
                axisBasis(axis, u, v);
                Vec4 col = (gizmoHot == axis) ? hotCol : cols[axis];
                float bs = gs * 0.075f;
                for (int i = 0; i < seg; ++i) {
                    float a0 = (static_cast<float>(i) / seg) * 2.0f * PI;
                    float a1 = (static_cast<float>(i + 1) / seg) * 2.0f * PI;
                    Vec3 p0 = se.pos + (u * std::cos(a0) + v * std::sin(a0)) * gs;
                    Vec3 p1 = se.pos + (u * std::cos(a1) + v * std::sin(a1)) * gs;
                    box((p0 + p1) * 0.5f, Vec3{bs, bs, bs}, col);
                }
            }
        } else {
            // mover/escalar: 3 setas (eixo + ponta); escalar tem ponta maior
            for (int axis = 0; axis < 3; ++axis) {
                Vec3 d = axisDir(axis);
                Vec4 col = (gizmoHot == axis) ? hotCol : cols[axis];
                Vec3 shaftScl = (axis == 0)    ? Vec3{gs, th, th}
                                 : axis == 1   ? Vec3{th, gs, th}
                                               : Vec3{th, th, gs};
                box(se.pos + d * (gs * 0.5f), shaftScl, col);
                float tip = (gizmoMode == 2) ? gs * 0.16f : gs * 0.11f;
                box(se.pos + d * (gs * 1.04f), Vec3{tip, tip, tip}, col);
            }
            if (gizmoMode == 2) {
                // centro = escala uniforme
                box(se.pos, Vec3{th * 3.2f, th * 3.2f, th * 3.2f},
                    (gizmoHot == -2) ? hotCol : Vec4{0.90f, 0.90f, 0.93f, 1.0f});
            }
        }
    }

    gl::BindFramebuffer(FRAMEBUFFER, 0);
}

} // namespace lior
