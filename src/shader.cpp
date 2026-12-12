#include "shader.h"

#include <vector>

#include "log.h"

namespace lior {

using namespace gl;

static bool compileStage(GLuint shader, const char* src, const char* label) {
    gl::ShaderSource(shader, 1, &src, nullptr);
    gl::CompileShader(shader);
    GLint ok = 0;
    gl::GetShaderiv(shader, COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        gl::GetShaderiv(shader, 0x8B84 /*INFO_LOG_LENGTH*/, &len);
        std::vector<char> buf(static_cast<size_t>(len > 1 ? len : 1));
        gl::GetShaderInfoLog(shader, static_cast<GLsizei>(buf.size()), nullptr, buf.data());
        log::errorf("Shader %s: %s", label, buf.data());
        return false;
    }
    return true;
}

bool Shader::compile(const char* vertexSrc, const char* fragmentSrc) {
    GLuint vs = gl::CreateShader(VERTEX_SHADER);
    if (!compileStage(vs, vertexSrc, "vertex")) return false;
    GLuint fs = gl::CreateShader(FRAGMENT_SHADER);
    if (!compileStage(fs, fragmentSrc, "fragment")) {
        gl::DeleteShader(vs);
        return false;
    }
    GLuint prog = gl::CreateProgram();
    gl::AttachShader(prog, vs);
    gl::AttachShader(prog, fs);
    gl::LinkProgram(prog);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    GLint ok = 0;
    gl::GetProgramiv(prog, LINK_STATUS, &ok);
    if (!ok) {
        char buf[2048] = {};
        gl::GetProgramInfoLog(prog, sizeof(buf), nullptr, buf);
        log::errorf("Link do programa: %s", buf);
        gl::DeleteProgram(prog);
        return false;
    }
    id = prog;
    return true;
}

void Shader::use() const { gl::UseProgram(id); }

GLint Shader::uni(const char* name) const { return gl::GetUniformLocation(id, name); }

void Shader::setMat4(const char* name, const Mat4& m) const {
    gl::UniformMatrix4fv(uni(name), 1, FALSE_, m.m);
}

void Shader::setVec3(const char* name, Vec3 v) const { gl::Uniform3f(uni(name), v.x, v.y, v.z); }

void Shader::setVec4(const char* name, Vec4 v) const {
    gl::Uniform4f(uni(name), v.x, v.y, v.z, v.w);
}

void Shader::setFloat(const char* name, float v) const { gl::Uniform1f(uni(name), v); }

void Shader::setInt(const char* name, int v) const { gl::Uniform1i(uni(name), v); }

void Shader::destroy() {
    if (id) gl::DeleteProgram(id);
    id = 0;
}

} // namespace lior
