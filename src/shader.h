#pragma once
// Programa de shader (vertex + fragment)
#include <string>

#include "gl.h"
#include "math.h"

namespace lior {

class Shader {
public:
    gl::GLuint id = 0;

    bool compile(const char* vertexSrc, const char* fragmentSrc);
    void use() const;
    gl::GLint uni(const char* name) const;
    void setMat4(const char* name, const Mat4& m) const;
    void setVec3(const char* name, Vec3 v) const;
    void setVec4(const char* name, Vec4 v) const;
    void setFloat(const char* name, float v) const;
    void setInt(const char* name, int v) const;
    void destroy();
};

} // namespace lior
