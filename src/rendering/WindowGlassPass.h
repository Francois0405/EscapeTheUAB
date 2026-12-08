#pragma once

// Requires the platform OpenGL headers. Transparent panes read opaque depth but
// never write it, and both faces of the glass remain visible.
namespace rendering {
class WindowGlassPass {
public:
    WindowGlassPass() {
        blend = glIsEnabled(GL_BLEND);
        cull = glIsEnabled(GL_CULL_FACE);
        depth = glIsEnabled(GL_DEPTH_TEST);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &write);
        glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &dstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &eqRGB);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eqAlpha);
        glEnable(GL_BLEND);
        glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
    }
    ~WindowGlassPass() {
        glBlendEquationSeparate(eqRGB, eqAlpha);
        glBlendFuncSeparate(srcRGB, dstRGB, srcAlpha, dstAlpha);
        glDepthMask(write);
        if (!blend) glDisable(GL_BLEND);
        if (cull) glEnable(GL_CULL_FACE);
        if (!depth) glDisable(GL_DEPTH_TEST);
    }
    WindowGlassPass(const WindowGlassPass&) = delete;
    WindowGlassPass& operator=(const WindowGlassPass&) = delete;
private:
    GLboolean blend{}, cull{}, depth{}, write{};
    GLint srcRGB{}, dstRGB{}, srcAlpha{}, dstAlpha{}, eqRGB{}, eqAlpha{};
};
} // namespace rendering
