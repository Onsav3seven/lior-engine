#pragma once
// Renderizador: cena -> framebuffer (textura) -> exibido no painel Viewport do editor
#include "camera.h"
#include "mesh.h"
#include "scene.h"
#include "shader.h"

namespace lior {

class Renderer {
public:
    bool init();
    void shutdown();

    // viewW/viewH em pixels do painel; ssaa = supersampling (1 ou 2)
    // selectedEntity >= 0 desenha o gizmo (modo: 0 mover, 1 rotacionar, 2 escalar);
    // gizmoHot = eixo em destaque (-1 = nenhum)
    void render(const Scene& scene, const Camera& cam, int viewW, int viewH, int ssaa,
                bool showGrid, int selectedEntity = -1, int gizmoMode = 0, int gizmoHot = -1,
                bool arenaView = false);

    gl::GLuint texture() const { return fboTex; }
    int drawCalls = 0;

private:
    void resize(int w, int h);

    gl::GLuint fbo = 0, fboTex = 0, depthRbo = 0;
    int fboW = 0, fboH = 0;
    Shader lit;
    Mesh cube, plane, grid;
};

} // namespace lior
