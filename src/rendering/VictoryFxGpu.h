#pragma once

// V7.6: dibujo de los efectos de la victoria, compartido por OpenGL de escritorio y OpenGL ES de Quest (mismos
// shaders salvo la cabecera `#version`). Requiere que las cabeceras GL de la plataforma ya esten incluidas.
//
// Un unico VAO/VBO y un unico glDrawArrays(GL_TRIANGLES) por ojo, mezcla aditiva sin escribir profundidad (los
// efectos quedan ocultos tras paredes y racks). No cambia camara, luces, sombras ni post-proceso; restaura el estado.
#include "src/rendering/VictoryFx.h"
#include "src/rendering/WindowGlassPass.h"

#include <glm/gtc/type_ptr.hpp>

#include <string>
#include <vector>

namespace rendering::victory_fx {

class Gpu {
public:
    // `gameViewProjection`: proyeccion * vista * (espacio de juego -> espacio de dibujo), es decir, lo que lleva un
    // punto de JUEGO a clip. `view`: vista del ojo que lleva juego a vista (para orientar quads y cintas).
    // `linearOutput`: true cuando el framebuffer es sRGB (Quest) y hay que linealizar el color.
    // Devuelve el numero de draw calls (0 si no hay secuencia o el shader no esta disponible).
    int Draw(const final_sequence::Presentation& presentation, const glm::mat4& gameViewProjection,
             const glm::mat4& gameView, bool es, bool linearOutput) {
        if (!presentation.active) return 0;
        if (failed_) return 0;
        Build(presentation, CameraFromView(gameView), batch_);
        if (batch_.empty()) return 0;
        if (!program_ && !Initialize(es)) { failed_ = true; return 0; }

        GLint oldProgram = 0, oldVao = 0, oldBuffer = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
        {
            WindowGlassPass transparentPass;   // blend + depth test, sin escribir profundidad ni culling; restaura al salir
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);   // aditivo: la luz se suma, nunca oscurece
            glUseProgram(program_);
            glUniformMatrix4fv(viewProjection_, 1, GL_FALSE, glm::value_ptr(gameViewProjection));
            glUniform1f(linear_, linearOutput ? 1.0f : 0.0f);
            glBindVertexArray(vao_);
            glBindBuffer(GL_ARRAY_BUFFER, vbo_);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch_.size() * sizeof(Vertex)), batch_.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch_.size()));
        }
        glBindVertexArray(static_cast<GLuint>(oldVao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldBuffer));
        glUseProgram(static_cast<GLuint>(oldProgram));
        return 1;
    }

    void Release() {
        if (vbo_) glDeleteBuffers(1, &vbo_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        if (program_) glDeleteProgram(program_);
        vbo_ = vao_ = program_ = 0;
        failed_ = false;
    }

private:
    static GLuint Compile(GLenum type, const std::string& source) {
        const GLuint shader = glCreateShader(type);
        const char* text = source.c_str();
        glShaderSource(shader, 1, &text, nullptr);
        glCompileShader(shader);
        GLint ok = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok != GL_TRUE) { glDeleteShader(shader); return 0; }
        return shader;
    }

    // Efecto decorativo: si el shader no compila, no se dibuja nada (nunca debe romper el juego ni el renderizado XR).
    bool Initialize(bool es) {
        const std::string version = es ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n";
        const std::string vs = version +
            "layout(location=0) in vec3 aPosition;\n"
            "layout(location=1) in vec4 aColor;\n"
            "layout(location=2) in vec2 aUv;\n"
            "uniform mat4 uViewProjection;\n"
            "out vec4 vColor; out vec2 vUv;\n"
            "void main(){ gl_Position = uViewProjection * vec4(aPosition, 1.0); vColor = aColor; vUv = aUv; }\n";
        const std::string fs = version +
            "in vec4 vColor; in vec2 vUv;\n"
            "uniform float uLinear;\n"
            "out vec4 outColor;\n"
            "void main(){\n"
            "  float f = 1.0 - clamp(length(vUv), 0.0, 1.0);\n"
            "  vec3 rgb = mix(vColor.rgb, pow(vColor.rgb, vec3(2.2)), uLinear);\n"
            "  outColor = vec4(rgb, vColor.a * f * f);\n"
            "}\n";
        const GLuint v = Compile(GL_VERTEX_SHADER, vs);
        const GLuint f = v ? Compile(GL_FRAGMENT_SHADER, fs) : 0;
        if (v && f) {
            program_ = glCreateProgram();
            glAttachShader(program_, v); glAttachShader(program_, f);
            glLinkProgram(program_);
            GLint linked = GL_FALSE;
            glGetProgramiv(program_, GL_LINK_STATUS, &linked);
            if (linked != GL_TRUE) { glDeleteProgram(program_); program_ = 0; }
        }
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!program_) return false;
        viewProjection_ = glGetUniformLocation(program_, "uViewProjection");
        linear_ = glGetUniformLocation(program_, "uLinear");
        GLint oldVao = 0, oldBuffer = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
        glGenVertexArrays(1, &vao_); glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_); glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(kMaxVertices * sizeof(Vertex)), nullptr, GL_STREAM_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, pos)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
        glEnableVertexAttribArray(2);
        glBindVertexArray(static_cast<GLuint>(oldVao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldBuffer));
        return true;
    }

    GLuint program_ = 0, vao_ = 0, vbo_ = 0;
    GLint viewProjection_ = -1, linear_ = -1;
    bool failed_ = false;
    std::vector<Vertex> batch_;
};

}   // namespace rendering::victory_fx
