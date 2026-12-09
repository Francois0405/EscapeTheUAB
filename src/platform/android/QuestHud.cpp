#include "QuestHud.h"
#include "src/vr/VrTextLayout.h"

#include "imgui.h"

#include <GLES3/gl3.h>
#include <android/log.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <array>

namespace entornvgi::platform::android {
namespace {
constexpr char kTag[] = "EntornVGI_quest";
constexpr float kPixelToMeter = 0.0024f;
constexpr float kFontRasterPixels = 52.0f;
constexpr float kFontGeometryScale = 13.0f / kFontRasterPixels;

constexpr char kVertex[] = R"(#version 300 es
layout(location=0) in vec2 aPosition;
layout(location=1) in vec2 aUv;
layout(location=2) in vec4 aColor;
uniform mat4 uMvp;
uniform float uScale;
out vec2 vUv;
out vec4 vColor;
void main() {
    vUv = aUv;
    vColor = aColor;
    gl_Position = uMvp * vec4(aPosition.x * uScale, -aPosition.y * uScale, 0.0, 1.0);
})";
constexpr char kFragment[] = R"(#version 300 es
precision mediump float;
uniform sampler2D uAtlas;
uniform float uAlpha;
in vec2 vUv;
in vec4 vColor;
out vec4 outColor;
void main() { outColor = vec4(vColor.rgb, vColor.a * texture(uAtlas, vUv).r * uAlpha); })";

struct HudVertex { float x, y, u, v; uint8_t r, g, b, a; };
constexpr char kVignetteVertex[] = R"(#version 300 es
out vec2 vNdc;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vNdc = p * 2.0 - 1.0;
    gl_Position = vec4(vNdc, 0.0, 1.0);
})";
constexpr char kVignetteFragment[] = R"(#version 300 es
precision mediump float;
in vec2 vNdc;
uniform vec2 uCenter;
uniform float uIntensity;
uniform float uFlat;
out vec4 outColor;
void main() {
    if (uFlat > 0.5) { outColor = vec4(0.0, 0.0, 0.0, uIntensity); return; }
    float r = length(vNdc - uCenter);
    float inner = mix(1.45, 0.45, clamp(uIntensity, 0.0, 1.0));
    float alpha = smoothstep(inner, inner + 0.55, r) * 0.95;
    outColor = vec4(0.0, 0.0, 0.0, alpha);
})";
constexpr char kTextureVertex[] = R"(#version 300 es
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";
constexpr char kTextureFragment[] = R"(#version 300 es
precision mediump float;
uniform sampler2D uTex;
in vec2 vUv;
out vec4 outColor;
void main() { outColor = vec4(texture(uTex, vUv).rgb, 1.0); })";
struct PointerVertex { glm::vec3 position; glm::vec4 color; };

constexpr char kPointerVertex[] = R"(#version 300 es
layout(location=0) in vec3 aPosition;
layout(location=1) in vec4 aColor;
uniform mat4 uViewProjection;
out vec4 vColor;
void main() { vColor = aColor; gl_Position = uViewProjection * vec4(aPosition, 1.0); })";
constexpr char kPointerFragment[] = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 outColor;
void main() { outColor = vColor; })";

GLuint Compile(GLenum type, const char* source)
{
	const GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint ok = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (ok != GL_TRUE) {
		char log[512]{};
		glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
		__android_log_print(ANDROID_LOG_ERROR, kTag, "Quest HUD shader: %s", log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}
} // namespace

struct QuestHud::Impl {
	ImFontAtlas atlas;
	ImFont* font{};
	ImFont* menuFont{};
	ImFont* CanvasFont() const { return activeCanvas == CanvasLayer::Main && menuFont ? menuFont : font; }
	GLuint texture{}, program{}, vao{}, vbo{};
	GLint mvp{-1}, scale{-1}, sampler{-1}, alpha{-1};
	std::array<std::vector<HudVertex>, static_cast<std::size_t>(CanvasLayer::Count)> canvases;
	CanvasLayer activeCanvas{CanvasLayer::Main};
	GLuint pointerProgram{}, pointerVao{}, pointerVbo{};
	GLint pointerViewProjection{-1};
	GLuint vignetteProgram{}, vignetteVao{}, textureProgram{};
	GLint vignetteCenter{-1}, vignetteIntensity{-1}, vignetteFlat{-1};
	std::vector<HudVertex> vertices;
};

QuestHud::QuestHud() = default;
QuestHud::~QuestHud() = default;
bool QuestHud::IsAvailable() const { return impl_ && impl_->program != 0; }

bool QuestHud::Initialize()
{
	impl_ = std::make_unique<Impl>();
	ImFontConfig config;
	config.SizePixels = kFontRasterPixels;
	config.PixelSnapH = false;
	config.OversampleH = 2;
	config.OversampleV = 2;
	// Prefer the headset's system sans-serif; no additional packaged font or network dependency.
	static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2013, 0x2014, 0x2026, 0x2026, 0};
	for (const char* path : {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/RobotoStatic-Regular.ttf"}) {
		std::ifstream file(path, std::ios::binary);
		if (!file || file.peek() == std::ifstream::traits_type::eof()) continue;
		impl_->font = impl_->atlas.AddFontFromFileTTF(path, kFontRasterPixels, &config, ranges);
		if (impl_->font && impl_->atlas.Build()) {
			__android_log_print(ANDROID_LOG_INFO, kTag, "Quest HUD: system sans-serif loaded");
			break;
		}
		impl_->atlas.Clear();
		impl_->font = nullptr;
	}
	if (!impl_->font) {
		impl_->font = impl_->atlas.AddFontDefault(&config);
		__android_log_print(ANDROID_LOG_INFO, kTag, "Quest HUD: using embedded fallback font");
	}
	// Match the embedded ImGui face that desktop's CinematicMenu uses,
	// without changing the existing Roboto wrist/subtitle/interaction fonts.
	ImFontConfig menuConfig;
	menuConfig.SizePixels = kFontRasterPixels;
	menuConfig.OversampleH = 2;
	menuConfig.OversampleV = 2;
	impl_->menuFont = impl_->atlas.AddFontDefault(&menuConfig);
	unsigned char* pixels = nullptr;
	int width = 0, height = 0;
	impl_->atlas.GetTexDataAsAlpha8(&pixels, &width, &height);
	if (!pixels || !impl_->font) { impl_.reset(); return false; }
	glGenTextures(1, &impl_->texture);
	glBindTexture(GL_TEXTURE_2D, impl_->texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	const GLuint vs = Compile(GL_VERTEX_SHADER, kVertex), fs = Compile(GL_FRAGMENT_SHADER, kFragment);
	if (!vs || !fs) { Shutdown(); return false; }
	impl_->program = glCreateProgram();
	glAttachShader(impl_->program, vs); glAttachShader(impl_->program, fs);
	glLinkProgram(impl_->program);
	glDeleteShader(vs); glDeleteShader(fs);
	GLint linked = GL_FALSE;
	glGetProgramiv(impl_->program, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) { Shutdown(); return false; }
	impl_->mvp = glGetUniformLocation(impl_->program, "uMvp");
	impl_->scale = glGetUniformLocation(impl_->program, "uScale");
	impl_->sampler = glGetUniformLocation(impl_->program, "uAtlas");
	impl_->alpha = glGetUniformLocation(impl_->program, "uAlpha");
	glGenVertexArrays(1, &impl_->vao);
	glGenBuffers(1, &impl_->vbo);
	glBindVertexArray(impl_->vao);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
	glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), reinterpret_cast<void*>(0));
	glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), reinterpret_cast<void*>(8));
	glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(HudVertex), reinterpret_cast<void*>(16));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	{
		const GLuint pvs = Compile(GL_VERTEX_SHADER, kPointerVertex), pfs = Compile(GL_FRAGMENT_SHADER, kPointerFragment);
		if (pvs && pfs) {
			impl_->pointerProgram = glCreateProgram();
			glAttachShader(impl_->pointerProgram, pvs); glAttachShader(impl_->pointerProgram, pfs);
			glLinkProgram(impl_->pointerProgram);
			GLint ok = GL_FALSE;
			glGetProgramiv(impl_->pointerProgram, GL_LINK_STATUS, &ok);
			if (ok != GL_TRUE) { glDeleteProgram(impl_->pointerProgram); impl_->pointerProgram = 0; }
		}
		if (pvs) glDeleteShader(pvs);
		if (pfs) glDeleteShader(pfs);
		if (impl_->pointerProgram) {
			impl_->pointerViewProjection = glGetUniformLocation(impl_->pointerProgram, "uViewProjection");
			glGenVertexArrays(1, &impl_->pointerVao);
			glGenBuffers(1, &impl_->pointerVbo);
			glBindVertexArray(impl_->pointerVao);
			glBindBuffer(GL_ARRAY_BUFFER, impl_->pointerVbo);
			glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PointerVertex), reinterpret_cast<void*>(0));
			glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(PointerVertex), reinterpret_cast<void*>(12));
			glBindVertexArray(0);
			glBindBuffer(GL_ARRAY_BUFFER, 0);
		}
	}
	{
		const GLuint vvs = Compile(GL_VERTEX_SHADER, kVignetteVertex), vfs = Compile(GL_FRAGMENT_SHADER, kVignetteFragment);
		if (vvs && vfs) {
			impl_->vignetteProgram = glCreateProgram();
			glAttachShader(impl_->vignetteProgram, vvs); glAttachShader(impl_->vignetteProgram, vfs);
			glLinkProgram(impl_->vignetteProgram);
			GLint ok = GL_FALSE;
			glGetProgramiv(impl_->vignetteProgram, GL_LINK_STATUS, &ok);
			if (ok != GL_TRUE) { glDeleteProgram(impl_->vignetteProgram); impl_->vignetteProgram = 0; }
		}
		if (vvs) glDeleteShader(vvs);
		if (vfs) glDeleteShader(vfs);
		if (impl_->vignetteProgram) {
			impl_->vignetteCenter = glGetUniformLocation(impl_->vignetteProgram, "uCenter");
			impl_->vignetteIntensity = glGetUniformLocation(impl_->vignetteProgram, "uIntensity");
			impl_->vignetteFlat = glGetUniformLocation(impl_->vignetteProgram, "uFlat");
			glGenVertexArrays(1, &impl_->vignetteVao);
		}
	}
	{
		const GLuint tvs = Compile(GL_VERTEX_SHADER, kTextureVertex), tfs = Compile(GL_FRAGMENT_SHADER, kTextureFragment);
		if (tvs && tfs) {
			impl_->textureProgram = glCreateProgram();
			glAttachShader(impl_->textureProgram, tvs); glAttachShader(impl_->textureProgram, tfs);
			glLinkProgram(impl_->textureProgram);
			GLint ok = GL_FALSE;
			glGetProgramiv(impl_->textureProgram, GL_LINK_STATUS, &ok);
			if (ok != GL_TRUE) { glDeleteProgram(impl_->textureProgram); impl_->textureProgram = 0; }
		}
		if (tvs) glDeleteShader(tvs);
		if (tfs) glDeleteShader(tfs);
	}
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest HUD ready (ImGui font atlas %dx%d)", width, height);
	return true;
}

void QuestHud::Shutdown()
{
	if (!impl_) return;
	if (impl_->textureProgram) glDeleteProgram(impl_->textureProgram);
	if (impl_->vignetteVao) glDeleteVertexArrays(1, &impl_->vignetteVao);
	if (impl_->vignetteProgram) glDeleteProgram(impl_->vignetteProgram);
	if (impl_->pointerVbo) glDeleteBuffers(1, &impl_->pointerVbo);
	if (impl_->pointerVao) glDeleteVertexArrays(1, &impl_->pointerVao);
	if (impl_->pointerProgram) glDeleteProgram(impl_->pointerProgram);
	if (impl_->vbo) glDeleteBuffers(1, &impl_->vbo);
	if (impl_->vao) glDeleteVertexArrays(1, &impl_->vao);
	if (impl_->program) glDeleteProgram(impl_->program);
	if (impl_->texture) glDeleteTextures(1, &impl_->texture);
	impl_.reset();
}

void QuestHud::Draw(const glm::mat4& viewProjection, const glm::mat4& panelToWorld)
{
	if (!IsAvailable() || lines_.empty()) return;
	ImFont* font = impl_->font;
	const float lineHeight = (font->FontSize + 12.0f) * kFontGeometryScale;
	float width = 0.0f;
	for (const HudLine& line : lines_)
		width = std::max(width, vr::text::Measure(line.text, [font](std::uint32_t cp) {
			const auto* glyph = font->FindGlyph(static_cast<ImWchar>(cp));
			return glyph ? glyph->AdvanceX * kFontGeometryScale : 0.0f;
		}));
	const float pad = 6.0f;
	const float panelW = width + 2 * pad, panelH = static_cast<float>(lines_.size()) * lineHeight + 2 * pad;
	const ImVec2 white = impl_->atlas.TexUvWhitePixel;
	auto& v = impl_->vertices;
	v.clear();
	const auto quad = [&](float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const glm::vec4& c) {
		const auto b = [](float f) { return static_cast<uint8_t>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
		const uint8_t r = b(c.r), g = b(c.g), bl = b(c.b), a = b(c.a);
		v.push_back({x0, y0, u0, v0, r, g, bl, a}); v.push_back({x1, y0, u1, v0, r, g, bl, a}); v.push_back({x1, y1, u1, v1, r, g, bl, a});
		v.push_back({x0, y0, u0, v0, r, g, bl, a}); v.push_back({x1, y1, u1, v1, r, g, bl, a}); v.push_back({x0, y1, u0, v1, r, g, bl, a});
	};
	// Panel is centred on its origin; y grows downwards in glyph space (flipped in the shader).
	const float left = -panelW * 0.5f, top = -panelH * 0.5f;
	quad(left, top, left + panelW, top + panelH, white.x, white.y, white.x, white.y, glm::vec4(0.02f, 0.03f, 0.05f, 0.72f));
	float y = top + pad;
	for (const HudLine& line : lines_) {
		float x = left + pad;
		vr::text::ForEachCodepoint(line.text, [&](std::uint32_t cp) {
			const ImFontGlyph* glyph = font->FindGlyph(static_cast<ImWchar>(cp));
			if (!glyph) return;
			quad(x + glyph->X0 * kFontGeometryScale, y + glyph->Y0 * kFontGeometryScale,
				x + glyph->X1 * kFontGeometryScale, y + glyph->Y1 * kFontGeometryScale,
				glyph->U0, glyph->V0, glyph->U1, glyph->V1, line.color);
			x += glyph->AdvanceX * kFontGeometryScale;
		});
		y += lineHeight;
	}
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->program);
	const glm::mat4 mvp = viewProjection * panelToWorld;
	glUniformMatrix4fv(impl_->mvp, 1, GL_FALSE, &mvp[0][0]);
	// Limit the hint panel's angular footprint even with the largest accessibility setting.
	const float pixelToMeter = std::min({kPixelToMeter * textScale_, 0.84f / panelW, 0.26f / panelH});
	glUniform1f(impl_->scale, pixelToMeter);
	glUniform1f(impl_->alpha, 1.0f);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, impl_->texture);
	glUniform1i(impl_->sampler, 0);
	glBindVertexArray(impl_->vao);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(HudVertex)), v.data(), GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size()));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glUseProgram(0);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (!blend) glDisable(GL_BLEND);
}

void QuestHud::DrawVignette(float centerX, float centerY, float intensity)
{
	if (!impl_ || !impl_->vignetteProgram || !(intensity > 0.004f)) return;
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->vignetteProgram);
	glUniform2f(impl_->vignetteCenter, centerX, centerY);
	glUniform1f(impl_->vignetteIntensity, intensity);
	glUniform1f(impl_->vignetteFlat, 0.0f);
	glBindVertexArray(impl_->vignetteVao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glUseProgram(0);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (!blend) glDisable(GL_BLEND);
}

void QuestHud::CanvasBegin(CanvasLayer layer)
{
	if (!impl_) return;
	impl_->activeCanvas = layer;
	impl_->canvases[static_cast<std::size_t>(layer)].clear();
}

void QuestHud::CanvasRect(float x0, float y0, float x1, float y1, const glm::vec4& c)
{
	if (!impl_) return;
	const ImVec2 white = impl_->atlas.TexUvWhitePixel;
	const auto b = [](float f) { return static_cast<uint8_t>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
	const uint8_t r = b(c.r), g = b(c.g), bl = b(c.b), a = b(c.a);
	auto& v = impl_->canvases[static_cast<std::size_t>(impl_->activeCanvas)];
	v.push_back({x0, y0, white.x, white.y, r, g, bl, a}); v.push_back({x1, y0, white.x, white.y, r, g, bl, a}); v.push_back({x1, y1, white.x, white.y, r, g, bl, a});
	v.push_back({x0, y0, white.x, white.y, r, g, bl, a}); v.push_back({x1, y1, white.x, white.y, r, g, bl, a}); v.push_back({x0, y1, white.x, white.y, r, g, bl, a});
}

void QuestHud::CanvasGradientRect(float x0, float y0, float x1, float y1, const glm::vec4& tl,
	const glm::vec4& tr, const glm::vec4& br, const glm::vec4& bl)
{
	if (!impl_ || x1 <= x0 || y1 <= y0) return;
	const auto uv = impl_->atlas.TexUvWhitePixel;
	const auto byte = [](float f) { return static_cast<uint8_t>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
	auto& v = impl_->canvases[static_cast<std::size_t>(impl_->activeCanvas)];
	const auto emit = [&](float x, float y, const glm::vec4& c) {
		v.push_back({x,y,uv.x,uv.y,byte(c.r),byte(c.g),byte(c.b),byte(c.a)});
	};
	emit(x0,y0,tl); emit(x1,y0,tr); emit(x1,y1,br);
	emit(x0,y0,tl); emit(x1,y1,br); emit(x0,y1,bl);
}

void QuestHud::CanvasLine(float x0, float y0, float x1, float y1, float thickness, const glm::vec4& c)
{
	if (!impl_ || thickness <= 0.0f) return;
	const glm::vec2 a(x0,y0), b(x1,y1), d = b-a;
	const float length = glm::length(d);
	if (!std::isfinite(length) || length < 0.001f) return;
	const glm::vec2 n(-d.y,d.x);
	const glm::vec2 offset = n * (thickness * 0.5f / length);
	const auto uv = impl_->atlas.TexUvWhitePixel;
	const auto byte = [](float f) { return static_cast<uint8_t>(std::clamp(f,0.0f,1.0f)*255.0f+0.5f); };
	const uint8_t r=byte(c.r), g=byte(c.g), bl=byte(c.b), alpha=byte(c.a);
	auto& v = impl_->canvases[static_cast<std::size_t>(impl_->activeCanvas)];
	const auto emit = [&](glm::vec2 p){v.push_back({p.x,p.y,uv.x,uv.y,r,g,bl,alpha});};
	emit(a+offset); emit(b+offset); emit(b-offset);
	emit(a+offset); emit(b-offset); emit(a-offset);
}

void QuestHud::CanvasChamferedRect(float x0, float y0, float x1, float y1, float corner, const glm::vec4& c)
{
	if (!impl_ || x1 <= x0 || y1 <= y0) return;
	corner = std::clamp(corner, 0.0f, .5f * std::min(x1-x0,y1-y0));
	const auto b = [](float f) { return static_cast<uint8_t>(std::clamp(f,0.0f,1.0f)*255.0f+.5f); };
	const ImVec2 uv = impl_->atlas.TexUvWhitePixel;
	const std::array<glm::vec2,8> outline{{{x0+corner,y0},{x1-corner,y0},{x1,y0+corner},{x1,y1-corner},
		{x1-corner,y1},{x0+corner,y1},{x0,y1-corner},{x0,y0+corner}}};
	auto& v = impl_->canvases[static_cast<std::size_t>(impl_->activeCanvas)];
	const auto emit = [&](glm::vec2 p){v.push_back({p.x,p.y,uv.x,uv.y,b(c.r),b(c.g),b(c.b),b(c.a)});};
	for (std::size_t i=0;i<outline.size();++i) {
		emit({(x0+x1)*.5f,(y0+y1)*.5f}); emit(outline[i]); emit(outline[(i+1)%outline.size()]);
	}
}

float QuestHud::CanvasTextWidth(const std::string& text, float scale) const
{
	if (!impl_ || !impl_->CanvasFont()) return 0.0f;
	return vr::text::Measure(text, [&](std::uint32_t cp) {
		const ImFontGlyph* glyph = impl_->CanvasFont()->FindGlyph(static_cast<ImWchar>(cp));
		return glyph ? glyph->AdvanceX * scale * kFontGeometryScale : 0.0f;
	});
}

float QuestHud::CanvasLineHeight(float scale) const { return impl_ && impl_->CanvasFont() ? impl_->CanvasFont()->FontSize * scale * kFontGeometryScale : 0.0f; }

void QuestHud::CanvasText(float x, float y, const std::string& text, float scale, const glm::vec4& c)
{
	if (!impl_ || !impl_->CanvasFont()) return;
	const auto b = [](float f) { return static_cast<uint8_t>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
	const uint8_t r = b(c.r), g = b(c.g), bl = b(c.b), a = b(c.a);
	auto& v = impl_->canvases[static_cast<std::size_t>(impl_->activeCanvas)];
	vr::text::ForEachCodepoint(text, [&](std::uint32_t cp) {
		const ImFontGlyph* glyph = impl_->CanvasFont()->FindGlyph(static_cast<ImWchar>(cp));
		if (!glyph) return;
		const float geometryScale = scale * kFontGeometryScale;
		const float x0 = x + glyph->X0 * geometryScale, x1 = x + glyph->X1 * geometryScale;
		const float y0 = y + glyph->Y0 * geometryScale, y1 = y + glyph->Y1 * geometryScale;
		v.push_back({x0, y0, glyph->U0, glyph->V0, r, g, bl, a}); v.push_back({x1, y0, glyph->U1, glyph->V0, r, g, bl, a}); v.push_back({x1, y1, glyph->U1, glyph->V1, r, g, bl, a});
		v.push_back({x0, y0, glyph->U0, glyph->V0, r, g, bl, a}); v.push_back({x1, y1, glyph->U1, glyph->V1, r, g, bl, a}); v.push_back({x0, y1, glyph->U0, glyph->V1, r, g, bl, a});
		x += glyph->AdvanceX * geometryScale;
	});
}

void QuestHud::CanvasDraw(const glm::mat4& viewProjection, const glm::mat4& panelToWorld, float pixelToMeter, float alpha, CanvasLayer layer, bool respectDepth)
{
	if (!IsAvailable() || !(alpha > 0.002f)) return;
	const auto& canvas = impl_->canvases[static_cast<std::size_t>(layer)];
	if (canvas.empty()) return;
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	const bool depthAware = respectDepth || layer == CanvasLayer::Watch || layer == CanvasLayer::Missions;
	GLboolean writeDepth = GL_TRUE;
	if (depthAware) { glGetBooleanv(GL_DEPTH_WRITEMASK,&writeDepth); glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); }
	else glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->program);
	const glm::mat4 mvp = viewProjection * panelToWorld;
	glUniformMatrix4fv(impl_->mvp, 1, GL_FALSE, &mvp[0][0]);
	glUniform1f(impl_->scale, pixelToMeter);
	glUniform1f(impl_->alpha, alpha);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, impl_->texture);
	glUniform1i(impl_->sampler, 0);
	glBindVertexArray(impl_->vao);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(canvas.size() * sizeof(HudVertex)), canvas.data(), GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(canvas.size()));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glUseProgram(0);
	if (depthAware) glDepthMask(writeDepth);
	if (depth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
	if (!blend) glDisable(GL_BLEND);
}

void QuestHud::DrawFullscreenTexture(unsigned int texture)
{
	if (!impl_ || !impl_->textureProgram || !impl_->vignetteVao) return;
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
	glUseProgram(impl_->textureProgram);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, texture);
	glUniform1i(glGetUniformLocation(impl_->textureProgram, "uTex"), 0);
	glBindVertexArray(impl_->vignetteVao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glUseProgram(0);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (blend) glEnable(GL_BLEND);
}

void QuestHud::DrawFade(float alpha)
{
	if (!impl_ || !impl_->vignetteProgram || !(alpha > 0.004f)) return;
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->vignetteProgram);
	glUniform2f(impl_->vignetteCenter, 0.0f, 0.0f);
	glUniform1f(impl_->vignetteIntensity, std::min(alpha, 1.0f));
	glUniform1f(impl_->vignetteFlat, 1.0f);
	glBindVertexArray(impl_->vignetteVao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glUseProgram(0);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (!blend) glDisable(GL_BLEND);
}

void QuestHud::DrawArc(const glm::mat4& viewProjection, const glm::vec3& eye, const std::vector<glm::vec3>& points, bool hasMarker, bool valid)
{
	if (!impl_ || !impl_->pointerProgram || points.size() < 2) return;
	std::vector<PointerVertex> v;
	const auto quad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec4& color) {
		v.push_back({a, color}); v.push_back({b, color}); v.push_back({c, color});
		v.push_back({a, color}); v.push_back({c, color}); v.push_back({d, color});
	};
	const glm::vec3 good(0.65f, 1.0f, 0.45f), bad(1.0f, 0.35f, 0.30f);
	const glm::vec3 base = valid ? good : bad;
	for (std::size_t i = 1; i < points.size(); ++i) {
		const glm::vec3 a = points[i - 1], b = points[i];
		const glm::vec3 direction = b - a;
		if (glm::length(direction) < 1.0e-4f) continue;
		glm::vec3 side = glm::cross(glm::normalize(direction), eye - a);
		if (glm::length(side) < 1.0e-5f) continue;
		side = glm::normalize(side) * 0.006f;
		const float fade = 0.75f - 0.35f * static_cast<float>(i) / static_cast<float>(points.size());
		quad(a - side, a + side, b + side, b - side, glm::vec4(base, fade));
	}
	if (hasMarker) {
		// Flat marker on the ground (XR render space: +Y is up). Plus = valid, rotated cross = invalid.
		const glm::vec3 centre = points.back() + glm::vec3(0.0f, 0.012f, 0.0f);
		const float arm = 0.17f, thick = 0.035f;
		const glm::vec3 ax = valid ? glm::vec3(1, 0, 0) : glm::normalize(glm::vec3(1, 0, 1));
		const glm::vec3 az = valid ? glm::vec3(0, 0, 1) : glm::normalize(glm::vec3(1, 0, -1));
		const auto bar = [&](const glm::vec3& along, const glm::vec3& across, const glm::vec4& color, float extra) {
			quad(centre - along * (arm + extra) - across * (thick + extra), centre + along * (arm + extra) - across * (thick + extra),
				centre + along * (arm + extra) + across * (thick + extra), centre - along * (arm + extra) + across * (thick + extra), color);
		};
		const glm::vec4 outline(0.02f, 0.03f, 0.05f, 0.6f), fill(base, 0.95f);
		bar(ax, az, outline, 0.012f); bar(az, ax, outline, 0.012f);
		bar(ax, az, fill, 0.0f); bar(az, ax, fill, 0.0f);
	}
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->pointerProgram);
	glUniformMatrix4fv(impl_->pointerViewProjection, 1, GL_FALSE, &viewProjection[0][0]);
	glBindVertexArray(impl_->pointerVao);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->pointerVbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(PointerVertex)), v.data(), GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size()));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glUseProgram(0);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (!blend) glDisable(GL_BLEND);
}

void QuestHud::DrawPointer(const glm::mat4& viewProjection, const glm::vec3& eye, const glm::vec3& origin,
	const glm::vec3& tip, bool hasCursor, bool interactable)
{
	if (!impl_ || !impl_->pointerProgram) return;
	glm::vec3 direction = tip - origin;
	const float length = glm::length(direction);
	if (!(length > 0.03f)) return;
	direction /= length;
	std::vector<PointerVertex> v;
	const auto quad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
		const glm::vec4& ca, const glm::vec4& cb, const glm::vec4& cc, const glm::vec4& cd) {
		v.push_back({a, ca}); v.push_back({b, cb}); v.push_back({c, cc});
		v.push_back({a, ca}); v.push_back({c, cc}); v.push_back({d, cd});
	};
	const glm::vec4 white(1.0f, 1.0f, 1.0f, 1.0f), warm(1.0f, 0.82f, 0.30f, 1.0f);
	const glm::vec4 base = interactable ? warm : white;
	const glm::vec3 baseRgb(base);
	glm::vec3 side = glm::cross(direction, eye - origin);
	if (glm::length(side) < 1.0e-4f) side = glm::cross(direction, glm::vec3(0, 1, 0));
	side = glm::normalize(side) * 0.0022f;
	// Thin translucent line, fading toward the tip (stronger when something can be used).
	const float nearAlpha = interactable ? 0.55f : 0.38f, farAlpha = interactable ? 0.38f : 0.14f;
	quad(origin - side, origin + side, tip + side, tip - side,
		glm::vec4(baseRgb, nearAlpha), glm::vec4(baseRgb, nearAlpha), glm::vec4(baseRgb, farAlpha), glm::vec4(baseRgb, farAlpha));
	if (hasCursor) {
		// Pixel-plus cursor, constant angular size, facing the ray: dark outline first, then the colour.
		glm::vec3 right = glm::cross(direction, glm::vec3(0, 1, 0));
		if (glm::length(right) < 1.0e-3f) right = glm::vec3(1, 0, 0);
		right = glm::normalize(right);
		const glm::vec3 up = glm::normalize(glm::cross(right, direction));
		const float pixel = std::max(length, 0.4f) * 0.0065f;
		const auto square = [&](const glm::vec3& centre, float half, const glm::vec4& color) {
			quad(centre - right * half - up * half, centre + right * half - up * half,
				centre + right * half + up * half, centre - right * half + up * half, color, color, color, color);
		};
		const glm::vec3 centre = tip - direction * 0.004f;
		const glm::vec2 offsets[] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		const glm::vec4 outline(0.02f, 0.03f, 0.05f, 0.65f);
		for (const glm::vec2& o : offsets) square(centre + (right * o.x + up * o.y) * pixel * 2.0f, pixel * 1.45f, outline);
		const glm::vec4 fill(baseRgb, 0.95f);
		for (const glm::vec2& o : offsets) square(centre - direction * 0.002f + (right * o.x + up * o.y) * pixel * 2.0f, pixel, fill);
	}
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->pointerProgram);
	glUniformMatrix4fv(impl_->pointerViewProjection, 1, GL_FALSE, &viewProjection[0][0]);
	glBindVertexArray(impl_->pointerVao);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->pointerVbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(PointerVertex)), v.data(), GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size()));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glUseProgram(0);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (!blend) glDisable(GL_BLEND);
}

} // namespace entornvgi::platform::android
