#pragma once

// A small desktop-only depth pass, using the same actual geometry as the scene.
// No materials, textures, new targets/sources or changes to the light slots.
// The map is reused until shutdown and rendered only with the phone light on.
#include "UniformCache.h"
#include <GL/glew.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <iostream>

namespace rendering
{
class FlashlightShadow
{
public:
    static constexpr int Resolution = 1024;
    static constexpr float Near = 0.04f, Far = 14.0f;

    template<class Draw>
    bool Render(const glm::vec3& origin, const glm::vec3& direction, Draw&& draw)
    {
        if (glm::length(direction) < 0.0001f || !Ensure()) return false;
        const glm::vec3 forward = glm::normalize(direction);
        const glm::vec3 up = std::abs(forward.z) < 0.95f ? glm::vec3(0,0,1) : glm::vec3(0,1,0);
        // Full aperture 102 degrees covers the 48-degree half-angle + PCF margin.
        vp_ = glm::perspective(glm::radians(102.0f), 1.0f, Near, Far) *
            glm::lookAt(origin, origin + forward, up);

        GLint drawFbo, readFbo, viewport[4], program, depthFunc, polygonMode[2];
        GLdouble depthRange[2], clearDepth;
        GLboolean depthMask;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
        glGetIntegerv(GL_POLYGON_MODE, polygonMode);
        glGetDoublev(GL_DEPTH_RANGE, depthRange);
        glGetDoublev(GL_DEPTH_CLEAR_VALUE, &clearDepth);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        const GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
        const GLboolean cull = glIsEnabled(GL_CULL_FACE);
        const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        const GLboolean polygonOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);

        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glViewport(0,0,Resolution,Resolution);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE); // thin walls and back-facing geometry also block light
        glDisable(GL_POLYGON_OFFSET_FILL);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
        glDepthRange(0.0,1.0);
        glClearDepth(1.0);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(program_);
        glUniformMatrix4fv(glGetUniformLocation(program_, "lightVP"), 1, GL_FALSE, &vp_[0][0]);
        draw(program_, vp_);

        glUseProgram(static_cast<GLuint>(program));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glDepthRange(depthRange[0],depthRange[1]);
        glClearDepth(clearDepth);
        glDepthFunc(static_cast<GLenum>(depthFunc));
        glDepthMask(depthMask);
        glPolygonMode(GL_FRONT_AND_BACK, static_cast<GLenum>(polygonMode[0]));
        if (!depthTest) glDisable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        if (polygonOffset) glEnable(GL_POLYGON_OFFSET_FILL);
        return true;
    }

    void BindForScene(GLuint program, bool valid)
    {
        const GLint enabled = glGetUniformLocation(program, "uFlashlightShadowEnabled");
        if (enabled < 0) return; // flat/Gouraud or standalone shader
        glUniform1i(enabled, valid ? GL_TRUE : GL_FALSE);
        if (!valid) return;
        glUniformMatrix4fv(glGetUniformLocation(program, "uFlashlightShadowVP"), 1, GL_FALSE, &vp_[0][0]);
        glUniform1i(glGetUniformLocation(program, "uFlashlightShadowMap"), 2);
        // Unit 0 = albedo, 1 = normal; use 2 without disturbing those bindings.
        GLint previousActive;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActive);
        glActiveTexture(GL_TEXTURE2);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glActiveTexture(static_cast<GLenum>(previousActive));
        bound_ = true;
    }

    void Unbind()
    {
        if (!bound_) return;
        GLint previousActive;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActive);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture_));
        glActiveTexture(static_cast<GLenum>(previousActive));
        bound_ = false;
    }

    void Destroy()
    {
        Unbind();
        if (fbo_) glDeleteFramebuffers(1, &fbo_);
        if (texture_) glDeleteTextures(1, &texture_);
        if (program_) { glcache::InvalidateProgram(program_); glDeleteProgram(program_); }
        fbo_ = texture_ = program_ = 0;
    }

private:
    GLuint fbo_ = 0, texture_ = 0, program_ = 0;
    GLint previousTexture_ = 0;
    bool bound_ = false, attempted_ = false;
    glm::mat4 vp_{1.0f};

    static GLuint Compile(GLenum type, const char* source)
    {
        GLuint shader = glCreateShader(type);
        if (!shader) return 0;
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024]{};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[flashlight] Depth shader: " << log << '\n';
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    bool Ensure()
    {
        if (attempted_) return fbo_ && texture_ && program_;
        attempted_ = true;
        constexpr const char* vertex = R"GLSL(#version 330 core
layout(location=0) in vec3 position;
uniform mat4 lightVP, modelMatrix;
void main() { gl_Position = lightVP * modelMatrix * vec4(position,1.0); }
)GLSL";
        constexpr const char* fragment = R"GLSL(#version 330 core
void main() {}
)GLSL";
        const GLuint vs = Compile(GL_VERTEX_SHADER, vertex), fs = Compile(GL_FRAGMENT_SHADER, fragment);
        if (vs && fs) {
            program_ = glCreateProgram();
            if (program_) {
                glAttachShader(program_, vs);
                glAttachShader(program_, fs);
                glLinkProgram(program_);
                GLint ok = GL_FALSE;
                glGetProgramiv(program_, GL_LINK_STATUS, &ok);
                if (!ok) { glDeleteProgram(program_); program_ = 0; }
            }
        }
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        if (!program_) { std::cerr << "[flashlight] Depth program unavailable; using local occluders.\n"; return false; }

        GLint drawFbo, readFbo, previousTexture;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
        glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, Resolution, Resolution, 0,
            GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glGenFramebuffers(1, &fbo_);
        bool complete = false;
        if (fbo_ && texture_) {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texture_, 0);
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
            complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        }
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
        if (!complete) {
            std::cerr << "[flashlight] Depth framebuffer unavailable; using local occluders.\n";
            Destroy();
        } else std::cout << "[flashlight] Shadow map 1024x1024 ready.\n";
        return complete;
    }
};
}
