#pragma once

// GLES counterpart of the PC phone's FlashlightShadow. One depth texture for
// both eyes, filled with the same meshes as the visible scene (no collision boxes).
#include "src/vr/QuestHeadlamp.h"
#include <GLES3/gl3.h>
#include <glm/gtc/type_ptr.hpp>
#include <string>

namespace entornvgi::platform::android {

class QuestHeadlampShadow {
public:
	QuestHeadlampShadow() = default;
	QuestHeadlampShadow(const QuestHeadlampShadow&) = delete;
	QuestHeadlampShadow& operator=(const QuestHeadlampShadow&) = delete;

	template<class CompileShader>
	bool Initialize(CompileShader compile, std::string& error)
	{
		const GLuint vs = compile(GL_VERTEX_SHADER, R"(#version 300 es
layout(location=0) in vec3 aPosition;
uniform mat4 uLightMvp;
void main() { gl_Position = uLightMvp * vec4(aPosition,1.0); }
)", error);
		const GLuint fs = vs ? compile(GL_FRAGMENT_SHADER, R"(#version 300 es
precision highp float;
void main() {}
)", error) : 0;
		if (!vs || !fs) { if (vs) glDeleteShader(vs); return false; }
		program_ = glCreateProgram();
		glAttachShader(program_, vs); glAttachShader(program_, fs);
		glLinkProgram(program_);
		glDeleteShader(vs); glDeleteShader(fs);
		GLint linked = GL_FALSE;
		glGetProgramiv(program_, GL_LINK_STATUS, &linked);
		if (!linked) { error = "headlamp depth shader link failed"; Destroy(); return false; }
		mvp_ = glGetUniformLocation(program_, "uLightMvp");
		GLint drawFbo, readFbo, binding;
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
		glGenTextures(1, &texture_);
		glBindTexture(GL_TEXTURE_2D, texture_);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT24, vr::headlamp::ShadowResolution, vr::headlamp::ShadowResolution);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
		glGenFramebuffers(1, &fbo_);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texture_, 0);
		const GLenum none = GL_NONE;
		glDrawBuffers(1, &none);
		glReadBuffer(GL_NONE);
		const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(binding));
		if (!complete || mvp_ < 0) { error = "headlamp depth framebuffer incomplete"; Destroy(); return false; }
		return true;
	}

	bool Ready() const { return program_ && fbo_ && texture_; }

	template<class Draw>
	void Render(Draw draw) const
	{
		if (!Ready()) return;
		GLint drawFbo, readFbo, viewport[4], program, vao, depthFunc, activeTexture, previousTexture;
		GLfloat depthRange[2], clearDepth;
		GLboolean depthMask;
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
		glGetIntegerv(GL_VIEWPORT, viewport);
		glGetIntegerv(GL_CURRENT_PROGRAM, &program);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
		glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
		glGetFloatv(GL_DEPTH_RANGE, depthRange);
		glGetFloatv(GL_DEPTH_CLEAR_VALUE, &clearDepth);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
		const GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
		const GLboolean cull = glIsEnabled(GL_CULL_FACE);
		const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
		const GLboolean offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
		// Avoid binding the render target as a sampler during its own depth pass.
		glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
		glActiveTexture(GL_TEXTURE2);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
		glBindTexture(GL_TEXTURE_2D, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
		glViewport(0, 0, vr::headlamp::ShadowResolution, vr::headlamp::ShadowResolution);
		glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE); glDisable(GL_POLYGON_OFFSET_FILL);
		glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
		glDepthRangef(0,1); glClearDepthf(1);
		glClear(GL_DEPTH_BUFFER_BIT);
		glUseProgram(program_);
		draw(mvp_);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
		glActiveTexture(static_cast<GLenum>(activeTexture));
		glUseProgram(static_cast<GLuint>(program));
		glBindVertexArray(static_cast<GLuint>(vao));
		glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
		glDepthFunc(static_cast<GLenum>(depthFunc)); glDepthMask(depthMask);
		glDepthRangef(depthRange[0],depthRange[1]); glClearDepthf(clearDepth);
		if (!depthTest) glDisable(GL_DEPTH_TEST);
		if (cull) glEnable(GL_CULL_FACE);
		if (scissor) glEnable(GL_SCISSOR_TEST);
		if (offset) glEnable(GL_POLYGON_OFFSET_FILL);
	}

	void Bind(GLint map, GLint vpLocation, const glm::mat4& vp) const
	{
		// Set even when off: sampler2D and sampler2DShadow must use different units.
		glUniform1i(map, 2);
		glUniformMatrix4fv(vpLocation, 1, GL_FALSE, glm::value_ptr(vp));
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, texture_);
		glActiveTexture(GL_TEXTURE0);
	}

	void Destroy()
	{
		if (fbo_) glDeleteFramebuffers(1, &fbo_);
		if (texture_) glDeleteTextures(1, &texture_);
		if (program_) glDeleteProgram(program_);
		fbo_ = texture_ = program_ = 0;
		mvp_ = -1;
	}

private:
	GLuint fbo_{}, texture_{}, program_{};
	GLint mvp_{-1};
};

} // namespace entornvgi::platform::android
