#pragma once
// Lior Engine — loader proprio do OpenGL (sem GLAD/GLEW/SDL)
// Tudo dentro de namespace para nao colidir com declaracoes de outras libs.
#include <cstdint>

namespace lior {
namespace gl {

using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLint = int;
using GLuint = unsigned int;
using GLsizei = int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLdouble = double;
using GLsizeiptr = std::intptr_t;
using GLintptr = std::intptr_t;

// Constantes (valores oficiais do OpenGL)
constexpr GLenum DEPTH_BUFFER_BIT = 0x00000100;
constexpr GLenum COLOR_BUFFER_BIT = 0x00004000;
constexpr GLenum LINES = 0x0001;
constexpr GLenum TRIANGLES = 0x0004;
constexpr GLenum SRC_ALPHA = 0x0302;
constexpr GLenum ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr GLenum LESS = 0x0201;
constexpr GLenum LEQUAL = 0x0203;
constexpr GLenum CULL_FACE = 0x0B44;
constexpr GLenum DEPTH_TEST = 0x0B71;
constexpr GLenum BLEND = 0x0BE2;
constexpr GLenum MULTISAMPLE = 0x809D;
constexpr GLenum TEXTURE_2D = 0x0DE1;
constexpr GLenum UNSIGNED_BYTE = 0x1401;
constexpr GLenum UNSIGNED_INT = 0x1405;
constexpr GLenum FLOAT = 0x1406;
constexpr GLenum RGBA = 0x1908;
constexpr GLenum RGBA8 = 0x8058;
constexpr GLenum NEAREST = 0x2600;
constexpr GLenum LINEAR = 0x2601;
constexpr GLenum TEXTURE_MAG_FILTER = 0x2800;
constexpr GLenum TEXTURE_MIN_FILTER = 0x2801;
constexpr GLenum TEXTURE_WRAP_S = 0x2802;
constexpr GLenum TEXTURE_WRAP_T = 0x2803;
constexpr GLenum CLAMP_TO_EDGE = 0x812F;
constexpr GLenum TEXTURE0 = 0x84C0;
constexpr GLenum VENDOR = 0x1F00;
constexpr GLenum RENDERER = 0x1F01;
constexpr GLenum VERSION = 0x1F02;
constexpr GLenum MAJOR_VERSION = 0x821B;
constexpr GLenum MINOR_VERSION = 0x821C;
constexpr GLenum ARRAY_BUFFER = 0x8892;
constexpr GLenum ELEMENT_ARRAY_BUFFER = 0x8893;
constexpr GLenum STATIC_DRAW = 0x88E4;
constexpr GLenum DYNAMIC_DRAW = 0x88E8;
constexpr GLenum FRAGMENT_SHADER = 0x8B30;
constexpr GLenum VERTEX_SHADER = 0x8B31;
constexpr GLenum COMPILE_STATUS = 0x8B81;
constexpr GLenum LINK_STATUS = 0x8B82;
constexpr GLenum UNPACK_ALIGNMENT = 0x0CF5;
constexpr GLenum FRAMEBUFFER_COMPLETE = 0x8CD5;
constexpr GLenum FRAMEBUFFER = 0x8D40;
constexpr GLenum RENDERBUFFER = 0x8D41;
constexpr GLenum COLOR_ATTACHMENT0 = 0x8CE0;
constexpr GLenum DEPTH_ATTACHMENT = 0x8D00;
constexpr GLenum DEPTH_COMPONENT24 = 0x81A6;
constexpr GLboolean FALSE_ = 0;
constexpr GLboolean TRUE_ = 1;

// Tabela de funcoes: X(tipo_de_retorno, nome_sem_gl, argumentos)
#define LIOR_GL_FUNC_LIST(X)                                                                    \
    X(void, Clear, GLbitfield mask)                                                             \
    X(void, ClearColor, GLfloat r, GLfloat g, GLfloat b, GLfloat a)                             \
    X(void, Enable, GLenum cap)                                                                 \
    X(void, Disable, GLenum cap)                                                                \
    X(void, DepthFunc, GLenum func)                                                             \
    X(void, DepthMask, GLboolean flag)                                                          \
    X(void, BlendFunc, GLenum src, GLenum dst)                                                  \
    X(void, Viewport, GLint x, GLint y, GLsizei w, GLsizei h)                                   \
    X(void, LineWidth, GLfloat width)                                                           \
    X(GLenum, GetError, void)                                                                   \
    X(void, PixelStorei, GLenum pname, GLint param)                                             \
    X(const GLubyte*, GetString, GLenum name)                                                   \
    X(void, GenTextures, GLsizei n, GLuint* textures)                                           \
    X(void, BindTexture, GLenum target, GLuint texture)                                         \
    X(void, DeleteTextures, GLsizei n, const GLuint* textures)                                  \
    X(void, TexImage2D, GLenum target, GLint level, GLint internalformat, GLsizei width,        \
       GLsizei height, GLint border, GLenum format, GLenum type, const void* pixels)            \
    X(void, TexParameteri, GLenum target, GLenum pname, GLint param)                            \
    X(void, ActiveTexture, GLenum texture)                                                      \
    X(void, DrawArrays, GLenum mode, GLint first, GLsizei count)                                \
    X(void, DrawElements, GLenum mode, GLsizei count, GLenum type, const void* indices)         \
    X(void, Finish, void)                                                                       \
    X(void, Flush, void)                                                                        \
    X(void, CullFace, GLenum mode)                                                              \
    X(void, FrontFace, GLenum mode)                                                             \
    X(void, Scissor, GLint x, GLint y, GLsizei w, GLsizei h)                                    \
    X(void, GenBuffers, GLsizei n, GLuint* buffers)                                             \
    X(void, BindBuffer, GLenum target, GLuint buffer)                                           \
    X(void, BufferData, GLenum target, GLsizeiptr size, const void* data, GLenum usage)         \
    X(void, DeleteBuffers, GLsizei n, const GLuint* buffers)                                    \
    X(void, GenVertexArrays, GLsizei n, GLuint* arrays)                                         \
    X(void, BindVertexArray, GLuint array)                                                      \
    X(void, DeleteVertexArrays, GLsizei n, const GLuint* arrays)                                \
    X(void, EnableVertexAttribArray, GLuint index)                                              \
    X(void, DisableVertexAttribArray, GLuint index)                                             \
    X(void, VertexAttribPointer, GLuint index, GLint size, GLenum type, GLboolean normalized,   \
       GLsizei stride, const void* pointer)                                                     \
    X(GLuint, CreateShader, GLenum type)                                                        \
    X(void, ShaderSource, GLuint shader, GLsizei count, const GLchar* const* string,            \
       const GLint* length)                                                                     \
    X(void, CompileShader, GLuint shader)                                                       \
    X(void, GetShaderiv, GLuint shader, GLenum pname, GLint* params)                            \
    X(void, GetShaderInfoLog, GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog) \
    X(void, DeleteShader, GLuint shader)                                                        \
    X(GLuint, CreateProgram, void)                                                              \
    X(void, AttachShader, GLuint program, GLuint shader)                                        \
    X(void, LinkProgram, GLuint program)                                                        \
    X(void, GetProgramiv, GLuint program, GLenum pname, GLint* params)                          \
    X(void, GetProgramInfoLog, GLuint program, GLsizei bufSize, GLsizei* length, GLchar* log)   \
    X(void, UseProgram, GLuint program)                                                         \
    X(void, DeleteProgram, GLuint program)                                                      \
    X(GLint, GetUniformLocation, GLuint program, const GLchar* name)                            \
    X(void, UniformMatrix4fv, GLint location, GLsizei count, GLboolean transpose,               \
       const GLfloat* value)                                                                    \
    X(void, Uniform1f, GLint location, GLfloat v0)                                              \
    X(void, Uniform3f, GLint location, GLfloat v0, GLfloat v1, GLfloat v2)                      \
    X(void, Uniform4f, GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3)          \
    X(void, Uniform1i, GLint location, GLint v0)                                                \
    X(GLint, GetAttribLocation, GLuint program, const GLchar* name)                             \
    X(void, GenFramebuffers, GLsizei n, GLuint* framebuffers)                                   \
    X(void, BindFramebuffer, GLenum target, GLuint framebuffer)                                 \
    X(void, FramebufferTexture2D, GLenum target, GLenum attachment, GLenum textarget,           \
       GLuint texture, GLint level)                                                             \
    X(void, DeleteFramebuffers, GLsizei n, const GLuint* framebuffers)                          \
    X(void, GenRenderbuffers, GLsizei n, GLuint* renderbuffers)                                 \
    X(void, BindRenderbuffer, GLenum target, GLuint renderbuffer)                               \
    X(void, RenderbufferStorage, GLenum target, GLenum internalformat, GLsizei width,           \
       GLsizei height)                                                                          \
    X(void, FramebufferRenderbuffer, GLenum target, GLenum attachment,                          \
       GLenum renderbuffertarget, GLuint renderbuffer)                                          \
    X(GLenum, CheckFramebufferStatus, GLenum target)                                            \
    X(void, DeleteRenderbuffers, GLsizei n, const GLuint* renderbuffers)                   \
    X(void, GenerateMipmap, GLenum target)

#define LIOR_GL_DECL(ret, name, ...) using PFN_##name = ret (*)(__VA_ARGS__); extern PFN_##name name;
LIOR_GL_FUNC_LIST(LIOR_GL_DECL)
#undef LIOR_GL_DECL

// Carrega todos os ponteiros. Retorna false se alguma funcao nao for encontrada.
bool loadFunctions();

} // namespace gl
} // namespace lior
