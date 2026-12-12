#include "mesh.h"

#include "log.h"

namespace lior {

using namespace gl;

void Mesh::create(const std::vector<Vertex>& verts, const std::vector<unsigned>& indices,
                  gl::GLenum prim) {
    primitive = prim;
    indexCount = static_cast<GLsizei>(indices.size());
    gl::GenVertexArrays(1, &vao);
    gl::BindVertexArray(vao);
    gl::GenBuffers(1, &vbo);
    gl::BindBuffer(ARRAY_BUFFER, vbo);
    gl::BufferData(ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)),
                   verts.data(), STATIC_DRAW);
    gl::GenBuffers(1, &ebo);
    gl::BindBuffer(ELEMENT_ARRAY_BUFFER, ebo);
    gl::BufferData(ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned)),
                   indices.data(), STATIC_DRAW);
    const GLsizei stride = static_cast<GLsizei>(sizeof(Vertex));
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 3, FLOAT, FALSE_, stride, reinterpret_cast<void*>(0));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 3, FLOAT, FALSE_, stride, reinterpret_cast<void*>(3 * sizeof(float)));
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribPointer(2, 4, FLOAT, FALSE_, stride, reinterpret_cast<void*>(6 * sizeof(float)));
    gl::EnableVertexAttribArray(3);
    gl::VertexAttribPointer(3, 2, FLOAT, FALSE_, stride, reinterpret_cast<void*>(10 * sizeof(float)));
    gl::BindVertexArray(0);
}

void Mesh::draw() const {
    if (!vao || indexCount <= 0) return;
    gl::BindVertexArray(vao);
    gl::DrawElements(primitive, indexCount, UNSIGNED_INT, nullptr);
    gl::BindVertexArray(0);
}

void Mesh::drawRange(GLsizei first, GLsizei count) const {
    if (!vao || count <= 0) return;
    gl::BindVertexArray(vao);
    gl::DrawElements(primitive, count, UNSIGNED_INT,
                     reinterpret_cast<void*>(static_cast<std::uintptr_t>(first) * sizeof(unsigned)));
    gl::BindVertexArray(0);
}

void Mesh::destroy() {
    if (vao) gl::DeleteVertexArrays(1, &vao);
    if (vbo) gl::DeleteBuffers(1, &vbo);
    if (ebo) gl::DeleteBuffers(1, &ebo);
    vao = vbo = ebo = 0;
    indexCount = 0;
}

static const float kFaceColors[6][4] = {
    {0.86f, 0.32f, 0.38f, 1.0f}, // -Z vermelho
    {0.27f, 0.73f, 0.84f, 1.0f}, // +Z ciano
    {0.96f, 0.72f, 0.27f, 1.0f}, // -X amarelo
    {0.45f, 0.41f, 0.90f, 1.0f}, // +X roxo
    {0.35f, 0.78f, 0.55f, 1.0f}, // +Y verde
    {0.86f, 0.48f, 0.85f, 1.0f}, // -Y magenta
};

Mesh makeCubeMesh() {
    const float v[8][3] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
                           {-1, -1, 1},  {1, -1, 1},  {1, 1, 1},  {-1, 1, 1}};
    const int faces[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 4, 7, 3},
                             {1, 5, 6, 2}, {3, 2, 6, 7}, {0, 1, 5, 4}};
    const float normals[6][3] = {{0, 0, -1}, {0, 0, 1}, {-1, 0, 0},
                                 {1, 0, 0},  {0, 1, 0}, {0, -1, 0}};
    std::vector<Vertex> verts;
    std::vector<unsigned> idx;
    verts.reserve(24);
    idx.reserve(36);
    for (int f = 0; f < 6; ++f) {
        unsigned base = static_cast<unsigned>(verts.size());
        for (int i = 0; i < 4; ++i) {
            const float* p = v[faces[f][i]];
            verts.push_back({p[0], p[1], p[2], normals[f][0], normals[f][1], normals[f][2],
                             kFaceColors[f][0], kFaceColors[f][1], kFaceColors[f][2],
                             kFaceColors[f][3]});
        }
        idx.push_back(base + 0);
        idx.push_back(base + 1);
        idx.push_back(base + 2);
        idx.push_back(base + 0);
        idx.push_back(base + 2);
        idx.push_back(base + 3);
    }
    Mesh m;
    m.create(verts, idx, TRIANGLES);
    return m;
}

Mesh makeGridMesh() {
    const float extent = 20.0f;
    const float minor[4] = {0.20f, 0.23f, 0.31f, 1.0f};
    const float major[4] = {0.31f, 0.35f, 0.47f, 1.0f};
    std::vector<Vertex> verts;
    std::vector<unsigned> idx;
    auto addLine = [&](float x0, float z0, float x1, float z1, const float* c) {
        unsigned base = static_cast<unsigned>(verts.size());
        verts.push_back({x0, 0, z0, 0, 1, 0, c[0], c[1], c[2], c[3]});
        verts.push_back({x1, 0, z1, 0, 1, 0, c[0], c[1], c[2], c[3]});
        idx.push_back(base);
        idx.push_back(base + 1);
    };
    for (int i = -20; i <= 20; ++i) {
        bool isMajor = (i % 5 == 0);
        const float* c = isMajor ? major : minor;
        float p = static_cast<float>(i);
        addLine(p, -extent, p, extent, c); // linha ao longo de Z
        addLine(-extent, p, extent, p, c); // linha ao longo de X
    }
    Mesh m;
    m.create(verts, idx, LINES);
    return m;
}

Mesh makePlaneMesh() {
    const float n[3] = {0, 1, 0};
    const float c[4] = {0.32f, 0.36f, 0.46f, 1.0f};
    std::vector<Vertex> verts = {
        {-0.5f, 0, -0.5f, n[0], n[1], n[2], c[0], c[1], c[2], c[3], 0, 0},
        {0.5f, 0, -0.5f, n[0], n[1], n[2], c[0], c[1], c[2], c[3], 1, 0},
        {0.5f, 0, 0.5f, n[0], n[1], n[2], c[0], c[1], c[2], c[3], 1, 1},
        {-0.5f, 0, 0.5f, n[0], n[1], n[2], c[0], c[1], c[2], c[3], 0, 1},
    };
    std::vector<unsigned> idx = {0, 1, 2, 0, 2, 3};
    Mesh m;
    m.create(verts, idx, TRIANGLES);
    return m;
}

} // namespace lior
