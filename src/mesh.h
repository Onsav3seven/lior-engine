#pragma once
// Malhas prontas da engine: cubo, grade do chao e plano
#include <vector>

#include "gl.h"

namespace lior {

struct Vertex {
    float px, py, pz;
    float nx, ny, nz;
    float r, g, b, a;
    float u = 0, v = 0; // coordenadas de textura
};

class Mesh {
public:
    gl::GLuint vao = 0, vbo = 0, ebo = 0;
    gl::GLsizei indexCount = 0;
    gl::GLenum primitive = gl::TRIANGLES;

    void create(const std::vector<Vertex>& verts, const std::vector<unsigned>& indices,
                gl::GLenum prim);
    void draw() const;
    void drawRange(gl::GLsizei first, gl::GLsizei count) const;
    void destroy();
};

Mesh makeCubeMesh();   // cubo 2x2x2 com cores por face (heranca visual da v0.1)
Mesh makeGridMesh();   // grade de linhas em y=0
Mesh makePlaneMesh();  // plano 1x1 em XZ com normal +Y

} // namespace lior
