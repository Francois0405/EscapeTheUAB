#include "QuestHud.h"

#include "imgui.h"

#include <GLES3/gl3.h>
#include <android/log.h>

#include <algorithm>
#include <cstdint>

namespace entornvgi::platform::android {
namespace {
constexpr char kTag[] = "EntornVGI_quest";
constexpr float kPixelToMeter = 0.0024f;  // 13 px glyphs are ~3 cm tall at the ~0.9 m panel distance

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
in vec2 vUv;
in vec4 vColor;
out vec4 outColor;
void main() { outColor = vec4(vColor.rgb, vColor.a * texture(uAtlas, vUv).r); })";

struct HudVertex { float x, y, u, v; uint8_t r, g, b, a; };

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
	GLuint texture{}, program{}, vao{}, vbo{};
	GLint mvp{-1}, scale{-1}, sampler{-1};
	std::vector<HudVertex> vertices;
};

QuestHud::QuestHud() = default;
QuestHud::~QuestHud() = default;
bool QuestHud::IsAvailable() const { return impl_ && impl_->program != 0; }

bool QuestHud::Initialize()
{
	impl_ = std::make_unique<Impl>();
	ImFontConfig config;
	config.SizePixels = 13.0f;
	config.PixelSnapH = true;
	impl_->font = impl_->atlas.AddFontDefault(&config);
	unsigned char* pixels = nullptr;
	int width = 0, height = 0;
	impl_->atlas.GetTexDataAsAlpha8(&pixels, &width, &height);
	if (!pixels || !impl_->font) { impl_.reset(); return false; }
	glGenTextures(1, &impl_->texture);
	glBindTexture(GL_TEXTURE_2D, impl_->texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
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
	glGenVertexArrays(1, &impl_->vao);
	glGenBuffers(1, &impl_->vbo);
	glBindVertexArray(impl_->vao);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->vbo);
	glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), reinterpret_cast<void*>(0));
	glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), reinterpret_cast<void*>(8));
	glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(HudVertex), reinterpret_cast<void*>(16));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest HUD ready (ImGui font atlas %dx%d)", width, height);
	return true;
}

void QuestHud::Shutdown()
{
	if (!impl_) return;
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
	const float lineHeight = font->FontSize + 3.0f;
	float width = 0.0f;
	for (const HudLine& line : lines_)
		width = std::max(width, font->CalcTextSizeA(font->FontSize, 10000.0f, 0.0f, line.text.c_str()).x);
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
		for (const char* p = line.text.c_str(); *p; ++p) {
			const ImFontGlyph* glyph = font->FindGlyph(static_cast<ImWchar>(static_cast<unsigned char>(*p)));
			if (!glyph) continue;
			quad(x + glyph->X0, y + glyph->Y0, x + glyph->X1, y + glyph->Y1, glyph->U0, glyph->V0, glyph->U1, glyph->V1, line.color);
			x += glyph->AdvanceX;
		}
		y += lineHeight;
	}
	const GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(impl_->program);
	const glm::mat4 mvp = viewProjection * panelToWorld;
	glUniformMatrix4fv(impl_->mvp, 1, GL_FALSE, &mvp[0][0]);
	glUniform1f(impl_->scale, kPixelToMeter);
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

} // namespace entornvgi::platform::android
