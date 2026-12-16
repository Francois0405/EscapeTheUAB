#include "QuestSceneRenderer.h"
#include "QuestObjParsing.h"
#include "QuestAstcTexture.h"
#include "src/physics/PhysicsScene.h"
#include "QuestHeadlampShadow.h"
#include "src/rendering/FrustumCulling.h"
#include "src/scene/ObjTextureOrientation.h"
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"
#include "src/rendering/ServerActivity.h"
#include "src/rendering/InfectionData.h"
#include "src/rendering/InfectionLayout.h"
#include "src/rendering/InfectionShaders.h"
#include "src/rendering/HirityOverload.h"
#include "src/rendering/FinalSequenceVisuals.h"
#include "src/rendering/VictoryFxGpu.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/rendering/GlesPhongPatch.h"
#include "src/rendering/BakedLightingController.h"
#include "QuestBakedLighting.h"
#include "QuestShaderSources.h"
#include "src/rendering/MenuStorm.h"
#include "src/rendering/HirityGaze.h"
#include "src/rendering/NavSigns.h"
#include "src/rendering/BloodDecal.h"
#include "src/gameplay/navigation/MazeSignRoute.h"
#include "src/vr/QuestAtmosphere.h"
#include "src/vr/QuestClueLighting.h"
#include "src/vr/QuestAccentLighting.h"
#include "src/rendering/AccentSurfaces.h"
#include "src/rendering/SignGlow.h"
#include "src/rendering/LocalFill.h"
#include "src/rendering/SpecimenGlass.h"
#include "src/gameplay/interaction/HelpTimers.h"
#include "src/rendering/NightApparition.h"
#include "src/vr/QuestHeadlamp.h"
#include "src/vr/VrSpaceTransforms.h"

#include <cstring>
#include <GLES3/gl3.h>
#include "src/rendering/WindowGlassPass.h"
#define STBI_NO_PKM
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/SOIL2/src/stb_image.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <map>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <android/log.h>
#include <sys/system_properties.h>

namespace entornvgi::platform::android {
namespace {

constexpr char kTag[] = "EntornVGI_quest";

// EscapeUAB camera culling v1: opt-in until stereo validation on the headset.
// Read once per process; change with adb setprop and restart the app.
bool QuestCameraCullEnabled() {
    static const bool enabled = [] {
        char value[PROP_VALUE_MAX]{};
        return __system_property_get("debug.escapetheuab.cull", value) > 0 && std::atoi(value) == 1;
    }();
    return enabled;
}
void LogCameraCullSample(const char* path, unsigned candidates, unsigned rejected) {
    // One sampled eye approximately every two seconds at 72 Hz stereo.
    static unsigned calls = 0;
    if (++calls % 288 != 0) return;
    __android_log_print(ANDROID_LOG_INFO, kTag,
        "Quest camera cull: path=%s enabled=%d candidates=%u rejected=%u submitted=%u (one eye, OBJ sections)",
        path, QuestCameraCullEnabled() ? 1 : 0, candidates, rejected, candidates - rejected);
}

constexpr int kMaxLights = 17;
static_assert(vr::headlamp::NativeSlot == 0 && vr::headlamp::SharedSlot == 3);
static_assert(vr::headlamp::Range == 9.0f);
static_assert(vr::headlamp::ShadowNear == 0.04f && vr::headlamp::ShadowFar == 9.0f);
constexpr int kDefaultIndirectOccluders = 8;    // Quest profile (desktop: 24); measured in VALIDATION.md
constexpr int kDefaultAreaSamples = 1;       // Quest profile (desktop: 4); measured in VALIDATION.md
constexpr int kMaxTextureSize = 2048;
constexpr std::size_t kDecodeThreads = 4;

struct Vertex { glm::vec3 position; glm::vec3 normal; glm::vec2 uv; };
struct MaterialData { glm::vec3 diffuse{1.0f}, ambient{0.2f}, specular{0.0f}, emission{0.0f}; float shininess{10.0f}; std::filesystem::path texture; };
struct Batch {
	std::string materialName;
	std::vector<Vertex> vertices;
	glm::vec3 diffuse{0.72f}, ambient{0.2f}, specular{0.0f}, emission{0.0f};
	float shininess{10.0f};
	std::filesystem::path texture;
	GLuint vao{};
	GLuint vbo{};
	GLsizei vertexCount{};
	float clueLight{}, clueCeiling{}; // resolved for printed image surfaces at load
	GLuint textureName{};  // resolved once at load; Draw never touches paths or the texture map
};
struct WindowGlassDraw { const Batch* batch; glm::mat4 matrix; };
struct ShadowBounds {
	glm::vec3 lo{std::numeric_limits<float>::max()}, hi{std::numeric_limits<float>::lowest()};
	bool valid{};
	void Add(const glm::vec3& point) { lo = glm::min(lo, point); hi = glm::max(hi, point); valid = true; }
	bool Outside(const glm::mat4& vp, const glm::mat4& model) const {
		return valid && BoxOutsideFrustum(vp, model, lo, hi);
	}
};
struct ObjModel { std::vector<Batch> batches; ShadowBounds bounds; };
struct GpuLight { glm::vec3 position{}, color{}, direction{}, attenuation{}; float outerCos{}, innerCos{}; };
struct GpuGlbPrimitive { GLuint vao{}, vbo{}, ebo{}, texture{}; GLsizei indexCount{}; glm::vec4 color{1.0f}; ShadowBounds bounds; };

std::vector<std::string> SplitMtlArguments(std::string_view text)
{
	std::vector<std::string> arguments;
	std::string token;
	char quote = 0;
	for (std::size_t i = 0; i < text.size(); ++i) {
		const char c = text[i];
		if (quote && c == '\\' && i + 1 < text.size() && (text[i + 1] == quote || text[i + 1] == '\\')) {
			token.push_back(text[++i]);
			continue;
		}
		if (quote) {
			if (c == quote) quote = 0;
			else token.push_back(c);
			continue;
		}
		if (c == '\'' || c == '"') { quote = c; continue; }
		if (std::isspace(static_cast<unsigned char>(c))) {
			if (!token.empty()) { arguments.push_back(std::move(token)); token.clear(); }
		} else token.push_back(c);
	}
	if (!token.empty()) arguments.push_back(std::move(token));
	return arguments;
}

std::string TrimMtlWhitespace(std::string value)
{
	while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
	return value;
}

std::string MtlMapFilename(std::string_view remainder)
{
	const std::vector<std::string> tokens = SplitMtlArguments(remainder);
	std::size_t cursor = 0;
	auto numeric = [](const std::string& value) {
		char* end = nullptr;
		std::strtof(value.c_str(), &end);
		return end != value.c_str() && *end == '\0';
	};
	while (cursor < tokens.size() && tokens[cursor].starts_with('-')) {
		const std::string& option = tokens[cursor++];
		if (option == "-o" || option == "-s" || option == "-t") {
			int consumed = 0;
			while (cursor < tokens.size() && consumed < 3 && numeric(tokens[cursor])) { ++cursor; ++consumed; }
		} else {
			const int arity = option == "-mm" ? 2 :
				(option == "-bm" || option == "-boost" || option == "-texres" || option == "-clamp" ||
				 option == "-blendu" || option == "-blendv" || option == "-cc" ||
				 option == "-imfchan" || option == "-type") ? 1 : -1;
			if (arity < 0 || cursor + static_cast<std::size_t>(arity) > tokens.size()) return {};
			cursor += static_cast<std::size_t>(arity);
		}
	}
	std::string filename;
	for (; cursor < tokens.size(); ++cursor) {
		if (!filename.empty()) filename.push_back(' ');
		filename += tokens[cursor];
	}
	std::replace(filename.begin(), filename.end(), '\\', '/');
	return filename;
}

GLuint Compile(GLenum type, const char* source, std::string& error)
{
	GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint compiled = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (compiled == GL_TRUE) return shader;
	std::array<char, 2048> log{};
	glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
	error = log.data();
	glDeleteShader(shader);
	return 0;
}

constexpr char kVertexShader[] = R"(
#version 300 es
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUv;
uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform mat4 uFlashlightShadowVP;
out vec4 vFlashlightClip;
out vec3 vWorldPosition;
out vec3 vWorldNormal;
out vec2 vUv;
void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPosition = world.xyz;
    vFlashlightClip = uFlashlightShadowVP * world;
    vWorldNormal = normalize(transpose(inverse(mat3(uModel))) * aNormal);
    vUv = aUv;
    gl_Position = uViewProjection * world;
})";

// kQuestFragmentShader (the original Quest scene shader) lives in QuestShaderSources.h.

// Visible light housings/diffusers: ordinary world geometry, same fog/depth in both eyes.
const std::string kFixtureVertexShader = std::string("#version 300 es\n") + rendering::accent::kFixtureVertexBody;
const std::string kFixtureFragmentShader = std::string(
	"#version 300 es\nprecision highp float;\n"
	"vec4 FixtureColor(vec3 lit, float clear) { return vec4(mix(vec3(0.00109,0.00170,0.00386), pow(lit,vec3(2.2)), clear),1.0); }\n")
	+ rendering::accent::kFixtureFragmentBody;
// Halo of the UAB sign, added in linear space.
const std::string kGlowVertexShader = std::string("#version 300 es\n") + rendering::sign::kGlowVertexBody;
const std::string kGlowFragmentShader = std::string(
	"#version 300 es\nprecision highp float;\n"
	"vec4 GlowColor(float g) { return vec4(pow(vec3(0.0,0.20,0.085) * g, vec3(2.2)) * 1.5, 1.0); }\n")
	+ rendering::sign::kGlowFragmentBody;
const std::string kGlassVertexShader = std::string("#version 300 es\n") + rendering::glass::kVertexBody;
const std::string kGlassFragmentShader = std::string(
	"#version 300 es\nprecision highp float;\n"
	"vec4 GlassColor(vec3 c) { return vec4(pow(c, vec3(2.2)) * 1.8, 1.0); }\n")
	+ rendering::glass::kFragmentBody;

// Separate tiny depth-tested pass, without post-processing, textures or per-eye simulation.
constexpr char kDustVertexShader[] = R"(
#version 300 es
layout(location=0) in vec3 aPosition;
layout(location=1) in vec4 aColor;
layout(location=2) in float aSize;
uniform mat4 uViewProjection;
out vec4 vColor;
void main() {
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
    gl_PointSize = clamp(aSize * 2.0 / max(gl_Position.w, 0.6), 1.0, 4.0);
    vColor = aColor;
})";
constexpr char kDustFragmentShader[] = R"(
#version 300 es
precision highp float;
in vec4 vColor;
out vec4 outColor;
void main() {
    float r = length(gl_PointCoord - vec2(0.5)) * 2.0;
    float alpha = vColor.a * (1.0 - smoothstep(0.1, 1.0, r));
    outColor = vec4(pow(vColor.rgb, vec3(2.2)), alpha);
})";

std::map<std::string, MaterialData> LoadMtl(const std::filesystem::path& path)
{
	std::map<std::string, MaterialData> materials;
	std::ifstream input(path);
	if (!input) return materials;
	std::string line, current;
	while (std::getline(input, line)) {
		std::istringstream stream(line);
		std::string command;
		if (!(stream >> command) || command.starts_with('#')) continue;
		if (command == "newmtl") { std::getline(stream >> std::ws, current); current = TrimMtlWhitespace(std::move(current)); materials.try_emplace(current); }
		else if (command == "Kd" && !current.empty()) {
			auto& color = materials[current].diffuse;
			stream >> color.r >> color.g >> color.b;
		}
		else if (command == "Ka" && !current.empty()) { auto& c = materials[current].ambient; stream >> c.r >> c.g >> c.b; }
		else if (command == "Ks" && !current.empty()) { auto& c = materials[current].specular; stream >> c.r >> c.g >> c.b; }
		else if (command == "Ke" && !current.empty()) { auto& c = materials[current].emission; stream >> c.r >> c.g >> c.b; }
		else if (command == "Ns" && !current.empty()) { float n = 10.0f; stream >> n; materials[current].shininess = std::clamp(n, 1.0f, 500.0f); }
		else if (command == "map_Kd" && !current.empty()) {
			std::string remainder;
			std::getline(stream >> std::ws, remainder);
			const std::string filename = MtlMapFilename(remainder);
			if (!filename.empty()) materials[current].texture = (path.parent_path() / filename).lexically_normal();
		}
	}
	return materials;
}

bool LoadObj(const std::filesystem::path& path, ObjModel& model, std::string& error)
{
	std::ifstream input(path);
	if (!input) { error = "OBJ cannot be opened: " + path.filename().string(); return false; }
	std::vector<glm::vec3> positions, normals;
	std::vector<glm::vec2> uvs;
	std::vector<std::filesystem::path> materialLibraries;
	std::unordered_map<std::string, std::size_t> batchForMaterial;
	auto getBatch = [&](const std::string& material) -> Batch& {
		auto found = batchForMaterial.find(material);
		if (found != batchForMaterial.end()) return model.batches[found->second];
		const std::size_t index = model.batches.size();
		batchForMaterial.emplace(material, index);
		model.batches.push_back(Batch{});
		model.batches.back().materialName = material;
		return model.batches.back();
	};
	std::string currentMaterial, line;
	std::size_t lineNumber = 0;
	while (std::getline(input, line)) {
		++lineNumber;
		std::istringstream stream(line);
		stream.imbue(std::locale::classic());
		std::string command;
		if (!(stream >> command) || command.starts_with('#')) continue;
		if (command == "v" || command == "vn") {
			glm::vec3 value{};
			if (!obj::ReadVector3(stream, value.x, value.y, value.z)) {
				error = path.filename().string() + ":" + std::to_string(lineNumber) + ": invalid OBJ " + command + " record";
				return false;
			}
			(command == "v" ? positions : normals).push_back(value);
		}
		else if (command == "vt") {
			glm::vec2 value{};
			if (!obj::ReadUv(stream, value.x, value.y)) {
				error = path.filename().string() + ":" + std::to_string(lineNumber) + ": invalid OBJ vt record";
				return false;
			}
			uvs.push_back(scene::ObjUvForOpenGL(value));
		}
		else if (command == "mtllib") {
			std::string libraries;
			std::getline(stream >> std::ws, libraries);
			for (const std::string& library : SplitMtlArguments(libraries)) {
				if (!library.empty()) materialLibraries.push_back((path.parent_path() / library).lexically_normal());
			}
		}
		else if (command == "usemtl") { std::getline(stream >> std::ws, currentMaterial); currentMaterial = TrimMtlWhitespace(std::move(currentMaterial)); }
		else if (command == "f") {
			std::vector<Vertex> face;
			std::string token;
			while (stream >> token) {
				if (token.starts_with('#')) break;
				std::size_t pi = 0, ti = 0, ni = 0;
				if (!obj::ParseFaceVertex(token, positions.size(), uvs.size(), normals.size(), pi, ti, ni)) {
					error = path.filename().string() + ":" + std::to_string(lineNumber) +
						": invalid OBJ face index '" + token + "' (v/vt/vn=" +
						std::to_string(positions.size()) + "/" + std::to_string(uvs.size()) + "/" +
						std::to_string(normals.size()) + ")";
					return false;
				}
				face.push_back({positions[pi], ni < normals.size() ? normals[ni] : glm::vec3(0.0f), ti < uvs.size() ? uvs[ti] : glm::vec2(0.0f)});
			}
			if (face.size() < 3) { error = "OBJ contains a face with fewer than three vertices"; return false; }
			const glm::vec3 faceNormal = glm::normalize(glm::cross(face[1].position - face[0].position, face[2].position - face[0].position));
			Batch& batch = getBatch(currentMaterial);
			for (std::size_t i = 1; i + 1 < face.size(); ++i) {
				for (const Vertex& source : {face[0], face[i], face[i + 1]}) {
					Vertex vertex = source;
					if (glm::length(vertex.normal) < 1.0e-5f) vertex.normal = faceNormal;
					batch.vertices.push_back(vertex);
				}
			}
		}
	}
	if (input.bad()) { error = "OBJ read failed: " + path.filename().string(); return false; }
	for (const auto& point : positions) model.bounds.Add(point);
	std::map<std::string, MaterialData> materials;
	for (const auto& library : materialLibraries) {
		auto loaded = LoadMtl(library);
		materials.insert(loaded.begin(), loaded.end());
	}
	for (Batch& batch : model.batches) {
		const auto material = materials.find(batch.materialName);
		if (material != materials.end()) {
			batch.diffuse = material->second.diffuse; batch.texture = material->second.texture;
			batch.ambient = material->second.ambient; batch.specular = material->second.specular;
			batch.emission = material->second.emission; batch.shininess = material->second.shininess;
		}
		if (batch.vertices.empty()) continue;
		glGenVertexArrays(1, &batch.vao);
		glGenBuffers(1, &batch.vbo);
		glBindVertexArray(batch.vao);
		glBindBuffer(GL_ARRAY_BUFFER, batch.vbo);
		glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.vertices.size() * sizeof(Vertex)), batch.vertices.data(), GL_STATIC_DRAW);
		glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
		glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
		glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
		glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
		batch.vertexCount = static_cast<GLsizei>(batch.vertices.size());
	}
	return !model.batches.empty();
}

// V7.2 maze comfort (Quest only; desktop keeps its look). The maze corridors are long, grazing views of one
// dark-brick texture with a full-strength normal map: the fine mortar detail aliased and shimmered while the
// head moved. Anisotropic filtering keeps grazing walls stable and the normal strength is halved there.
// Geometry, UVs, lights, collisions and the blood arrows are untouched.
bool IsMazeWall(const std::string& id) { return id.rfind("laberinto_sala3_pared", 0) == 0; }
float MazeNormalStrengthScale(const std::string& id) { return IsMazeWall(id) ? 0.45f : 1.0f; }
void SetAnisotropy(GLuint texture, float level)
{
	if (!texture) return;
	static float maxAnisotropy = -1.0f;
	if (maxAnisotropy < 0.0f) {
		maxAnisotropy = 1.0f;
		const char* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
		if (extensions && std::strstr(extensions, "GL_EXT_texture_filter_anisotropic"))
			glGetFloatv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */, &maxAnisotropy);
	}
	if (maxAnisotropy <= 1.0f) return;
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, std::min(level, maxAnisotropy));
}

glm::mat4 ObjectMatrix(const SceneObject& object)
{
	glm::mat4 model = glm::translate(glm::mat4(1.0f), object.position);
	model = glm::rotate(model, glm::radians(object.eulerRotation.z), glm::vec3(0, 0, 1));
	model = glm::rotate(model, glm::radians(object.eulerRotation.y), glm::vec3(0, 1, 0));
	model = glm::rotate(model, glm::radians(object.eulerRotation.x), glm::vec3(1, 0, 0));
	return glm::scale(model, object.escala);
}

} // namespace

struct QuestSceneRenderer::Impl {
	struct AccentLocations { GLint top{-1}, axis{-1}, size{-1}; };
	static AccentLocations AccentUniforms(GLuint program)
	{
		return {glGetUniformLocation(program, "uQuestAccentTop"),
			glGetUniformLocation(program, "uQuestAccentAxis"), glGetUniformLocation(program, "uQuestAccentSize")};
	}
	void BindAccent(const AccentLocations& loc, const vr::accent::Surface* surface = nullptr, float boost = 0.0f) const
	{
		if (!surface || !surface->Valid()) { glUniform4f(loc.top, 0,0,0,0); return; }
		const auto& a = *surface;
		const float strength = a.twoSided ? 1.0f + 0.6f * boost : 0.95f * boardIntensity;
		glUniform4f(loc.top, a.top.x,a.top.y,a.top.z,strength);
		glUniform4f(loc.axis, a.outward.x,a.outward.y,a.outward.z,a.twoSided ? 1.0f : 0.0f);
		glUniform2f(loc.size,a.halfWidth,a.height);
	}
	GLuint program{};
	AccentLocations accent{};
	std::unordered_map<std::string, vr::accent::Surface> doorAccents;
	std::vector<vr::accent::FixtureVertex> fixtureVertices;
	GLuint fixtureProgram{}, fixtureVao{}, fixtureVbo{};
	GLuint glowProgram{}, glowVao{};
	glm::mat4 signModel{1.0f};
	bool hasSign{};
	GLuint glassProgram{}, glassVao{};
	glm::mat4 specimenModel{1.0f};
	rendering::localfill::State localFill{};
	GLint fixtureViewProjection{-1}, fixtureEye{-1}, fixtureFog{-1}, fixtureBoard{-1};
	double accentSeconds{};
	rendering::SceneLight corridorSpill{};
	bool hasCorridorSpill{};
	GLint fixtureBoost{-1};
	int exitFirst{}, exitCount{};   // fixtures of the classroom exit inside fixtureVertices
	float exitHighlight{};
	float Highlight(const std::string& doorId) const { return doorId == game::help::kClassroomExitDoorId ? exitHighlight : 0.0f; }
	float boardIntensity{1.0f};
	// Shared desktop shader (phong_shdrML) state.
	struct PhongLightLocations { GLint on, position, diffuse, specular, attenuation, restricted, spotDirection, spotCos, spotInner, spotExp, area, axisU, axisV, halfSize; };
	// HIRITY_CORRUPTION_V9: uniform locations of the surface-mask effect (same GLSL text as desktop).
	struct InfectionLocations {
		GLint time{-1}, activity{-1}, regA{-1}, regB{-1}, regC{-1}, mask{-1}, maskSeconds{-1},
			green{-1}, lilac{-1}, base{-1}, params{-1}, lampTint{-1};
	};
	struct Phong {
		InfectionLocations infection;
		GLuint program{}, zeroBlock{};
		bool ready{};
		GLint shadowMap{-1}, shadowVP{-1}, shadowEnabled{-1};
		GLint hintFlat{-1}, hintLamp{-1};
		GLint inverseView{-1}, projection{-1}, view{-1}, model{-1}, texture0{-1}, textur{-1}, flagInvertY{-1}, worldTiling{-1}, worldTileSize{-1}, normalMap{-1}, hasNormalMap{-1}, normalMapStrength{-1}, fixedLight{-1}, swMaterial{-1},
			swIntensity{-1}, ambient{-1}, materialEmissionFlag{-1}, modulate{-1}, matEmission{-1}, matAmbient{-1}, matDiffuse{-1}, matSpecular{-1}, matShininess{-1},
			dirtStrength{-1}, dirtScale{-1}, dirtSeed{-1}, lampScale{-1}, clueLight{-1}, textureEmission{-1};
		PhongLightLocations lights[kMaxLights]{};
	AccentLocations accent{};
	} phong;
	// Baked light visibility (docs/lighting-hybrid-v2/QUEST.md). The controller decides, the GL object uploads.
	rendering::BakedLightingController bakedController;
	QuestBakedLightingGl bakedGl;
	std::vector<rendering::SceneLight> bakedSlotLamps;   // lamps uploaded to slots 4.., in slot order
	bool bakedVariant{};                                // the linked program was built with ENTORN_BAKED_LIGHTING
	std::vector<SceneObject> bakedLoadObjects;          // Load-time scene: what the shader's occluders and lamps describe
	bool bakedStarted{};
	rendering::SceneLighting lighting;
	std::vector<rendering::SceneLight> sceneLights;
	rendering::menu_storm::Clock stormClock;
	float stormStrength{};
	std::array<rendering::SceneLight, rendering::menu_storm::SlotCount> stormLights{};
	rendering::SceneLight headlamp{};
	QuestHeadlampShadow headlampShadow;
	glm::mat4 headlampVP{1.0f}, headlampXrVP{1.0f};
	GLint shadowMap{-1}, shadowVP{-1};
	InfectionLocations infection;
	GLint hintFlat{-1}, hintLamp{-1};
	GLint xrToGame{-1}, viewProjection{-1}, model{-1}, color{-1}, texture{-1}, hasTexture{-1}, normalTexture{-1}, hasNormalMap{-1}, normalMapStrength{-1}, worldTiling{-1}, tileSize{-1}, lightCount{-1};
	std::array<GLint, kMaxLights> lightPositions{}, lightColors{}, lightSpots{}, lightAttenuations{};
	GLint cameraPosition{-1}, fogDensity{-1}, directScale{-1}, ambientBase{-1}, indirectIntensity{-1},
		indirectFloorColor{-1}, indirectSkyColor{-1}, materialEmission{-1}, exposure{-1}, clueLight{-1};
	GLuint dustProgram{}, dustVao{}, dustVbo{};
	rendering::victory_fx::Gpu victoryFx;   // V7.6: efectos de la victoria (lazy; un draw call por ojo)
	GLint dustViewProjection{-1};
	GLuint mazeDecalProgram{}, mazeDecalVao{}, mazeDecalVbo{};
	GLint mazeDecalInk{-1}, mazeDecalViewProjection{-1}, mazeDecalModel{-1}, mazeDecalTexture{-1}, mazeDecalOpacity{-1},
		mazeDecalAmbient{-1}, mazeDecalLightOn{-1}, mazeDecalLightPosition{-1}, mazeDecalLightDirection{-1},
		mazeDecalLightColor{-1}, mazeDecalLightCone{-1}, mazeDecalLightAttenuation{-1};
	std::array<GLuint, 4> mazeDecalTextures{};
	// Puzzle 3 blood stain and the code beneath it: transparent decals, as on desktop (BloodDecal.*).
	struct StainDecal { glm::mat4 model; GLuint texture; float opacity; bool ink; };
	std::vector<StainDecal> stainDecals;
	game::nav::NavMap mazeNavMap;
	game::nav::MazeSignRoute mazeNavRoute;      // ruta activa (copia de la fase vigente)
	game::nav::MazeGuidance mazeGuidance;       // ida (hacia la caja fuerte) y regreso (hacia la salida)
	bool mazeNavToExit{};
	bool mazeNavigationActive{};
	glm::vec3 mazeNavigationPosition{};
	std::array<rendering::DustEmitter, rendering::kMaxLights - rendering::kFirstSceneLightSlot> dustEmitters{};
	std::size_t dustEmitterCount{};
	int dustCount{};
	std::unordered_map<std::string, ObjModel> models;
	std::unordered_map<std::string, GLuint> textures;
	std::unordered_map<const glb::GlbImage*, GLuint> glbTextures;
	std::unordered_map<const glb::GlbPrimitive*, GpuGlbPrimitive> glbPrimitives;
	std::filesystem::path sceneDirectory;
	std::vector<GpuLight> lights;
	struct DrawItem { const ObjModel* model; std::size_t objectIndex; GLuint overrideTexture; bool hasOverride; GLuint overrideNormalTexture;
		// Parametric walls with doors/windows are drawn as generated sections (same as desktop and physics).
		std::vector<glm::mat4> sectionMatrices;
		// Hiriti only: the optional local face variants (null when that set was not packaged).
		std::array<const ObjModel*, 13> hirityFaces{};
		vr::accent::Surface accent{}; };
	std::vector<DrawItem> drawItems;
	uint64_t textureBytes{};
	double textureDecodeMs{}, textureUploadMs{};

	// File read + decode (+ optional downscale) touches no GL state, so it may run on worker
	// threads. Only UploadTexture needs the EGL context and always runs on the render thread.
	struct DecodedTexture {
		std::string key;
		std::string name;
		int width{}, height{}, channels{}, originalWidth{}, originalHeight{};
		std::vector<stbi_uc> rgba;
		double decodeMs{};
		std::filesystem::path path;                          // original image, for the fallback after a failed ASTC upload
		std::optional<astc::Sidecar> astc;                   // set when a valid <image>.ktx2 replaces the decode
	};

	static void HalveTexture(DecodedTexture& t)
	{
		const int nw = std::max(1, t.width / 2), nh = std::max(1, t.height / 2);
		std::vector<stbi_uc> half(static_cast<std::size_t>(nw) * nh * 4);
		for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) {
			const int x0 = std::min(2 * x, t.width - 1), x1 = std::min(2 * x + 1, t.width - 1);
			const int y0 = std::min(2 * y, t.height - 1), y1 = std::min(2 * y + 1, t.height - 1);
			for (int c = 0; c < 4; ++c) {
				const int sum = t.rgba[(static_cast<std::size_t>(y0) * t.width + x0) * 4 + c] +
					t.rgba[(static_cast<std::size_t>(y0) * t.width + x1) * 4 + c] +
					t.rgba[(static_cast<std::size_t>(y1) * t.width + x0) * 4 + c] +
					t.rgba[(static_cast<std::size_t>(y1) * t.width + x1) * 4 + c];
				half[(static_cast<std::size_t>(y) * nw + x) * 4 + c] = static_cast<stbi_uc>((sum + 2) / 4);
			}
		}
		t.rgba = std::move(half); t.width = nw; t.height = nh;
	}

	static DecodedTexture DecodeTexture(const std::filesystem::path& path, bool srgb, bool allowAstc = true)
	{
		DecodedTexture out;
		out.key = path.string();
		out.name = path.filename().string();
		out.path = path;
		const auto start = PerfClock::now();
		if (allowAstc) {
			if (auto sidecar = astc::LoadSidecar(path, srgb, kMaxTextureSize)) {
				const auto& level = sidecar->info.levels[sidecar->firstLevel];
				out.width = static_cast<int>(level.width); out.height = static_cast<int>(level.height); out.channels = 4;
				out.originalWidth = static_cast<int>(sidecar->info.width); out.originalHeight = static_cast<int>(sidecar->info.height);
				out.astc = std::move(sidecar);
				out.decodeMs = MsBetween(start, PerfClock::now());
				return out;
			}
		}
		stbi_uc* pixels = stbi_load(out.key.c_str(), &out.width, &out.height, &out.channels, STBI_rgb_alpha);
		if (pixels) {
			out.originalWidth = out.width; out.originalHeight = out.height;
			out.rgba.assign(pixels, pixels + static_cast<std::size_t>(out.width) * out.height * 4);
			stbi_image_free(pixels);
			// Quest renders ~1.7k x 1.8k per eye; 4096^2 albedo only costs memory and bandwidth.
			while (std::max(out.width, out.height) > kMaxTextureSize) HalveTexture(out);
		}
		out.decodeMs = MsBetween(start, PerfClock::now());
		return out;
	}

	GLuint UploadTexture(DecodedTexture&& decoded, bool srgb)
	{
		textureDecodeMs += decoded.decodeMs;
		if (decoded.astc) {
			const auto astcStart = PerfClock::now();
			if (const GLuint astcName = astc::Upload(*decoded.astc)) {
				glFinish();
				const double astcMs = MsBetween(astcStart, PerfClock::now());
				textureUploadMs += astcMs;
				textureBytes += decoded.astc->gpuBytes;
				__android_log_print(ANDROID_LOG_INFO, kTag, "Quest GLES texture ready: %s (%dx%d ASTC %ux%u%s, %.1f MB, load %.0f ms, upload %.0f ms)",
					decoded.name.c_str(), decoded.width, decoded.height, decoded.astc->info.blockW, decoded.astc->info.blockH,
					decoded.width != decoded.originalWidth ? " capped" : "", decoded.astc->gpuBytes / 1048576.0, decoded.decodeMs, astcMs);
				textures.emplace(decoded.key, astcName);
				return astcName;
			}
			__android_log_print(ANDROID_LOG_WARN, kTag, "Quest ASTC upload failed for %s; using the original image", decoded.name.c_str());
			const std::string key = decoded.key;
			decoded = DecodeTexture(decoded.path, srgb, false);
			decoded.key = key;
		}
		if (decoded.rgba.empty()) {
			__android_log_print(ANDROID_LOG_WARN, kTag, "Quest GLES texture decode failed: %s", decoded.name.c_str());
			textures.emplace(decoded.key, 0);
			return 0;
		}
		const auto uploadStart = PerfClock::now();
		GLuint name = 0;
		glGenTextures(1, &name);
		glBindTexture(GL_TEXTURE_2D, name);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		// PNG and OBJ map_Kd files are color/albedo data. Decode their sRGB values
		// during sampling so the GLES lighting shader operates in linear space and
		// the OpenXR sRGB swapchain can encode the final fragment correctly.
		glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, decoded.width, decoded.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, decoded.rgba.data());
		glGenerateMipmap(GL_TEXTURE_2D);
		const GLenum uploadError = glGetError();
		if (uploadError != GL_NO_ERROR) {
			__android_log_print(ANDROID_LOG_ERROR, kTag, "Quest GLES texture upload failed: %s (%dx%d), GL error 0x%x",
				decoded.name.c_str(), decoded.width, decoded.height, uploadError);
			glDeleteTextures(1, &name);
			textures.emplace(decoded.key, 0);
			return 0;
		}
		glFinish();  // attribute the upload cost to this texture in the load log
		const double uploadMs = MsBetween(uploadStart, PerfClock::now());
		textureUploadMs += uploadMs;
		const uint64_t bytes = static_cast<uint64_t>(decoded.width) * decoded.height * 4 * 4 / 3;  // RGBA8 plus full mip chain
		textureBytes += bytes;
		__android_log_print(ANDROID_LOG_INFO, kTag, "Quest GLES texture ready: %s (%dx%d%s, %d channels, %.1f MB, decode %.0f ms, upload %.0f ms)",
			decoded.name.c_str(), decoded.width, decoded.height,
			decoded.width != decoded.originalWidth ? " downscaled" : "", decoded.channels, bytes / 1048576.0, decoded.decodeMs, uploadMs);
		textures.emplace(decoded.key, name);
		return name;
	}

	// ---- HIRITY_CORRUPTION_V9 (Quest). Compiled for Android only: not built or run on the development PC. ----
	static constexpr int kInfectionMaskUnit = 12;
	GLuint infectionMask{};
	bool infectionMaskTried{};
	rendering::infection::RootsData roots;
	GLuint rootsProgram{}, rootsVao{}, rootsVbo{}, rootsIbo{};
	bool rootsTried{};
	GLint rootsLoc[11]{};
	std::filesystem::path infectionDirectory() const
	{
		return (sceneDirectory / ".." / "models" / "hirity_core" / "infection").lexically_normal();
	}
	static InfectionLocations QueryInfection(GLuint program)
	{
		InfectionLocations l;
		const auto U = [&](const char* name) { return glGetUniformLocation(program, name); };
		l.time = U("uInfectionTime"); l.activity = U("uInfectionActivity");
		l.regA = U("uInfRegA"); l.regB = U("uInfRegB"); l.regC = U("uInfRegC");
		l.mask = U("uInfectionMask"); l.maskSeconds = U("uInfectionMaskSeconds");
		l.green = U("uInfectionGreen"); l.lilac = U("uInfectionLilac"); l.base = U("uInfectionBase");
		l.params = U("uInfectionParams"); l.lampTint = U("uLampEmissionTintDelta");
		return l;
	}
	// The program must be current. Leaves uInfectionTime at 0: no object receives anything until SetInfectionObject.
	void BeginInfection(const InfectionLocations& l)
	{
		using namespace rendering::infection;
		if (l.time < 0) return;
		if (!infectionMaskTried) {
			infectionMaskTried = true;
			GLint units = 0; glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
			if (units > kInfectionMaskUnit)
				infectionMask = LoadTexture(infectionDirectory() / std::filesystem::path(kMaskFile).filename(), false);
		}
		std::array<float, kRegionCount * 4> a{}, b{}, c{};
		for (int i = 0; i < kRegionCount; ++i) {
			const Region& r = kRegions[i];
			a[i*4+0] = r.uMin; a[i*4+1] = r.uMax; a[i*4+2] = r.vMin; a[i*4+3] = r.vMax;
			b[i*4+0] = r.plane; b[i*4+1] = r.sign * static_cast<float>(r.axis + 1); b[i*4+2] = r.tolerance;
			c[i*4+0] = r.atlasX; c[i*4+1] = r.atlasY; c[i*4+2] = r.atlasW; c[i*4+3] = r.atlasH;
		}
		if (l.regA >= 0) glUniform4fv(l.regA, kRegionCount, a.data());
		if (l.regB >= 0) glUniform4fv(l.regB, kRegionCount, b.data());
		if (l.regC >= 0) glUniform4fv(l.regC, kRegionCount, c.data());
		if (l.mask >= 0 && infectionMask) glUniform1i(l.mask, kInfectionMaskUnit);
		if (l.maskSeconds >= 0) glUniform1f(l.maskSeconds, kMaskSeconds);
		if (l.green >= 0) glUniform3f(l.green, kGreenSrgb[0], kGreenSrgb[1], kGreenSrgb[2]);
		if (l.lilac >= 0) glUniform3f(l.lilac, kLilacSrgb[0], kLilacSrgb[1], kLilacSrgb[2]);
		if (l.base >= 0) glUniform3f(l.base, kBaseSrgb[0], kBaseSrgb[1], kBaseSrgb[2]);
		if (l.params >= 0) glUniform4f(l.params, kTransitionStart, kTransitionEnd, kSpatialSpreadSeconds, kRevealSoftSeconds);
		if (l.activity >= 0) glUniform1f(l.activity, Activity());
		glUniform1f(l.time, 0.0f);
		if (infectionMask) {
			glActiveTexture(GL_TEXTURE0 + kInfectionMaskUnit); glBindTexture(GL_TEXTURE_2D, infectionMask);
			glActiveTexture(GL_TEXTURE0);
		}
	}
	static bool IsInfectionReceiver(const std::string& id)
	{
		for (int i = 0; i < rendering::infection::kReceiverCount; ++i)
			if (id == rendering::infection::kReceivers[i]) return true;
		return false;
	}
	// Per object: the receivers sample the atlas, every other object keeps uInfectionTime = 0 (no contamination).
	void SetInfectionObject(const InfectionLocations& l, const std::string& id)
	{
		if (l.time < 0) return;
		using namespace rendering::infection;
		const bool on = infectionMask && IsInfectionReceiver(id);
		glUniform1f(l.time, on ? std::max(SanitiseSeconds(EffectiveSeconds(rendering::server_activity::Time())), 0.001f) : 0.0f);
		if (l.lampTint >= 0) {
			if (id == rendering::server_activity::FixtureId) {
				const auto t = FixtureEmissionTint(EffectiveSeconds(rendering::server_activity::Time()));
				glUniform3f(l.lampTint, t[0] - 1.0f, t[1] - 1.0f, t[2] - 1.0f);
			} else glUniform3f(l.lampTint, 0.0f, 0.0f, 0.0f);
		}
	}
	void EndInfection(const InfectionLocations& l)
	{
		if (l.time >= 0) glUniform1f(l.time, 0.0f);
		if (l.lampTint >= 0) glUniform3f(l.lampTint, 0.0f, 0.0f, 0.0f);
	}
	// Ratio applied to the fixture light colour (peak preserved), identical to SceneLighting.cpp on desktop.
	static glm::vec3 FixtureLightRatio(const glm::vec3& colour)
	{
		const auto t = rendering::infection::FixtureTint(rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
		const float peak = std::max({colour.r, colour.g, colour.b, 1e-4f});
		return glm::vec3(t[0], t[1], t[2]) * peak / glm::max(colour, glm::vec3(1e-4f));
	}
	bool EnsureRoots()
	{
		if (rootsProgram) return true;
		if (rootsTried) return false;
		rootsTried = true;
		std::string error;
		if (!rendering::infection::LoadRoots(infectionDirectory() / std::filesystem::path(rendering::infection::kRootsFile).filename(), roots, error)) {
			__android_log_print(ANDROID_LOG_WARN, kTag, "Infection roots disabled: %s", error.c_str());
			return false;
		}
		const auto compile = [&](GLenum type, const std::string& source) {
			const GLuint shader = glCreateShader(type);
			const char* text = source.c_str();
			glShaderSource(shader, 1, &text, nullptr); glCompileShader(shader);
			GLint ok = GL_FALSE; glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
			if (ok != GL_TRUE) { char log[512]{}; glGetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
				__android_log_print(ANDROID_LOG_WARN, kTag, "Infection roots shader: %s", log); glDeleteShader(shader); return GLuint{}; }
			return shader;
		};
		const GLuint vs = compile(GL_VERTEX_SHADER, rendering::infection::EsVariant(rendering::infection::kRootsVertexGl, false));
		const GLuint fs = compile(GL_FRAGMENT_SHADER, rendering::infection::EsVariant(rendering::infection::kRootsFragmentGl, true));
		if (!vs || !fs) { glDeleteShader(vs); glDeleteShader(fs); return false; }
		const GLuint program = glCreateProgram();
		glAttachShader(program, vs); glAttachShader(program, fs); glLinkProgram(program);
		glDeleteShader(vs); glDeleteShader(fs);
		GLint ok = GL_FALSE; glGetProgramiv(program, GL_LINK_STATUS, &ok);
		if (ok != GL_TRUE) { glDeleteProgram(program); return false; }
		rootsProgram = program;
		const char* names[11] = {"uVP", "uTime", "uParams", "uGreen", "uLilac", "uBase", "uActivity", "uCamera", "uLight", "uFog", "uGrowSeconds"};
		for (int i = 0; i < 11; ++i) rootsLoc[i] = glGetUniformLocation(program, names[i]);
		using rendering::infection::RootVertex;
		glGenVertexArrays(1, &rootsVao); glGenBuffers(1, &rootsVbo); glGenBuffers(1, &rootsIbo);
		glBindVertexArray(rootsVao);
		glBindBuffer(GL_ARRAY_BUFFER, rootsVbo);
		glBufferData(GL_ARRAY_BUFFER, roots.vertices.size() * sizeof(RootVertex), roots.vertices.data(), GL_STATIC_DRAW);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rootsIbo);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, roots.indices.size() * sizeof(std::uint32_t), roots.indices.data(), GL_STATIC_DRAW);
		const GLsizei stride = sizeof(RootVertex);
		glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(RootVertex, center)));
		glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(RootVertex, direction)));
		glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(RootVertex, radius)));
		glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(RootVertex, angle)));
		glBindVertexArray(0);
		return true;
	}
	// vpGame maps GAME coordinates to clip space. A handful of draw calls, static buffers, no per-frame rebuild.
	void DrawRoots(const glm::mat4& vpGame, const glm::vec3& cameraGame, float fog, RenderCounters& counters)
	{
		using namespace rendering::infection;
		const double seconds = EffectiveSeconds(rendering::server_activity::Time());
		if (seconds <= 0.0 || !EnsureRoots()) return;
		const GLboolean cull = glIsEnabled(GL_CULL_FACE);
		glDisable(GL_CULL_FACE);
		glUseProgram(rootsProgram);
		glUniformMatrix4fv(rootsLoc[0], 1, GL_FALSE, glm::value_ptr(vpGame));
		glUniform1f(rootsLoc[1], SanitiseSeconds(seconds));
		glUniform4f(rootsLoc[2], kTransitionStart, kTransitionEnd, kSpatialSpreadSeconds, 0.0f);
		glUniform3f(rootsLoc[3], kGreenSrgb[0], kGreenSrgb[1], kGreenSrgb[2]);
		glUniform3f(rootsLoc[4], kLilacSrgb[0], kLilacSrgb[1], kLilacSrgb[2]);
		glUniform3f(rootsLoc[5], kBaseSrgb[0], kBaseSrgb[1], kBaseSrgb[2]);
		glUniform1f(rootsLoc[6], Activity());
		glUniform3f(rootsLoc[7], cameraGame.x, cameraGame.y, cameraGame.z);
		glUniform3f(rootsLoc[8], 4.16f, -4.95f, -0.40f);
		glUniform1f(rootsLoc[9], fog);
		glUniform1f(rootsLoc[10], kRootGrowSeconds);
		glBindVertexArray(rootsVao);
		for (const RootSector& sector : roots.sectors) {
			glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(sector.indexCount), GL_UNSIGNED_INT,
				reinterpret_cast<const void*>(static_cast<std::uintptr_t>(sector.firstIndex) * 4));
			++counters.drawCalls; counters.triangles += static_cast<uint32_t>(sector.indexCount / 3);
		}
		glBindVertexArray(0);
		if (cull) glEnable(GL_CULL_FACE);
	}
	void ReleaseInfection()
	{
		if (rootsProgram) glDeleteProgram(rootsProgram);
		if (rootsVao) glDeleteVertexArrays(1, &rootsVao);
		if (rootsVbo) glDeleteBuffers(1, &rootsVbo);
		if (rootsIbo) glDeleteBuffers(1, &rootsIbo);
		rootsProgram = rootsVao = rootsVbo = rootsIbo = 0; rootsTried = false;
	}

	GLuint LoadTexture(const std::filesystem::path& path, bool srgb = true)
	{
		const std::string key = path.string() + (srgb ? "#srgb" : "#linear");
		if (auto found = textures.find(key); found != textures.end()) return found->second;
		astc::DetectSupport();
		DecodedTexture decoded = DecodeTexture(path, srgb);
		decoded.key = key;
		return UploadTexture(std::move(decoded), srgb);
	}

	// Decode all not-yet-loaded textures on up to kDecodeThreads workers, then upload on this thread.
	void PreloadTextures(const std::vector<std::filesystem::path>& paths, bool srgb = true)
	{
		std::vector<std::filesystem::path> pending;
		std::unordered_map<std::string, bool> seen;
		for (const auto& path : paths) {
			const std::string key = path.string() + (srgb ? "#srgb" : "#linear");
			if (textures.contains(key) || !seen.emplace(key, true).second) continue;
			pending.push_back(path);
		}
		astc::DetectSupport();  // render thread: workers below only read the cached result
		std::atomic<std::size_t> next{0};
		std::mutex mutex;
		std::condition_variable ready;
		std::vector<std::optional<DecodedTexture>> results(pending.size());
		std::vector<std::thread> workers;
		const std::size_t workerCount = std::min<std::size_t>(kDecodeThreads, pending.size());
		for (std::size_t w = 0; w < workerCount; ++w)
			workers.emplace_back([&] {
				for (;;) {
					const std::size_t i = next.fetch_add(1);
					if (i >= pending.size()) break;
					DecodedTexture decoded = DecodeTexture(pending[i], srgb);
					decoded.key += srgb ? "#srgb" : "#linear";
					std::lock_guard lock(mutex);
					results[i] = std::move(decoded);
					ready.notify_all();
				}
			});
		// Upload in input order as soon as each result exists; decode of later files overlaps uploads.
		for (std::size_t i = 0; i < pending.size(); ++i) {
			std::optional<DecodedTexture> decoded;
			{
				std::unique_lock lock(mutex);
				ready.wait(lock, [&] { return results[i].has_value(); });
				decoded = std::move(results[i]);
				results[i].reset();
			}
			UploadTexture(std::move(*decoded), srgb);
		}
		for (auto& worker : workers) worker.join();
	}

	GLuint LoadGlbTexture(const glb::GlbImage& image)
	{
		if (auto found = glbTextures.find(&image); found != glbTextures.end()) return found->second;
		if (image.bytes.empty() || image.bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return 0;
		int width = 0, height = 0, channels = 0;
		stbi_uc* pixels = stbi_load_from_memory(image.bytes.data(), static_cast<int>(image.bytes.size()),
			&width, &height, &channels, STBI_rgb_alpha);
		if (!pixels) {
			__android_log_print(ANDROID_LOG_WARN, kTag, "Quest GLES GLB texture decode failed (%s, %zu bytes)",
				image.mimeType.c_str(), image.bytes.size());
			return 0;
		}
		GLuint name = 0;
		glGenTextures(1, &name);
		glBindTexture(GL_TEXTURE_2D, name);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		// glb::GlbImage here is a primitive base-color image, which is also sRGB.
		glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		glGenerateMipmap(GL_TEXTURE_2D);
		const GLenum uploadError = glGetError();
		stbi_image_free(pixels);
		if (uploadError != GL_NO_ERROR) {
			__android_log_print(ANDROID_LOG_ERROR, kTag, "Quest GLES GLB texture upload failed (%dx%d, GL error 0x%x)", width, height, uploadError);
			glDeleteTextures(1, &name);
			return 0;
		}
		glbTextures.emplace(&image, name);
		textureBytes += static_cast<uint64_t>(width) * height * 4 * 4 / 3;
		__android_log_print(ANDROID_LOG_INFO, kTag, "Quest GLES GLB texture ready (%dx%d, %d channels)", width, height, channels);
		return name;
	}


	void InitializeDust()
	{
		std::string error;
		const GLuint vertex = Compile(GL_VERTEX_SHADER, kDustVertexShader, error);
		const GLuint fragment = vertex ? Compile(GL_FRAGMENT_SHADER, kDustFragmentShader, error) : 0;
		if (vertex && fragment) {
			dustProgram = glCreateProgram();
			glAttachShader(dustProgram, vertex); glAttachShader(dustProgram, fragment);
			glLinkProgram(dustProgram);
			GLint linked = GL_FALSE;
			glGetProgramiv(dustProgram, GL_LINK_STATUS, &linked);
			if (linked != GL_TRUE) {
				std::array<char, 2048> log{};
				glGetProgramInfoLog(dustProgram, static_cast<GLsizei>(log.size()), nullptr, log.data());
				error = log.data();
				glDeleteProgram(dustProgram); dustProgram = 0;
			}
		}
		if (vertex) glDeleteShader(vertex);
		if (fragment) glDeleteShader(fragment);
		if (!dustProgram) {
			__android_log_print(ANDROID_LOG_WARN, kTag, "Quest dust unavailable: %s", error.c_str());
			return;  // Decorative effect: never cause the XR cube fallback.
		}
		dustViewProjection = glGetUniformLocation(dustProgram, "uViewProjection");
		glGenVertexArrays(1, &dustVao); glGenBuffers(1, &dustVbo);
		GLint oldVao = 0, oldBuffer = 0;
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
		glBindVertexArray(dustVao); glBindBuffer(GL_ARRAY_BUFFER, dustVbo);
		glBufferData(GL_ARRAY_BUFFER, vr::atmosphere::kMaxDust * sizeof(rendering::DustParticle), nullptr, GL_STREAM_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(rendering::DustParticle), nullptr); glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(rendering::DustParticle), reinterpret_cast<void*>(3 * sizeof(float))); glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(rendering::DustParticle), reinterpret_cast<void*>(7 * sizeof(float))); glEnableVertexAttribArray(2);
		glBindVertexArray(static_cast<GLuint>(oldVao)); glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldBuffer));
		__android_log_print(ANDROID_LOG_INFO, kTag, "Quest dust ready: %zu emitters, max %d particles per stereo frame", dustEmitterCount, vr::atmosphere::kMaxDust);
	}

	void InitializeSignGlow()
	{
		if (!hasSign) return;
		std::string error;
		const GLuint vertex = Compile(GL_VERTEX_SHADER,kGlowVertexShader.c_str(),error);
		const GLuint fragment = vertex ? Compile(GL_FRAGMENT_SHADER,kGlowFragmentShader.c_str(),error) : 0;
		if (vertex && fragment) {
			glowProgram = glCreateProgram();
			glAttachShader(glowProgram,vertex); glAttachShader(glowProgram,fragment); glLinkProgram(glowProgram);
			GLint linked = GL_FALSE; glGetProgramiv(glowProgram,GL_LINK_STATUS,&linked);
			if (linked != GL_TRUE) { glDeleteProgram(glowProgram); glowProgram = 0; }
		}
		if (vertex) glDeleteShader(vertex);
		if (fragment) glDeleteShader(fragment);
		if (glowProgram) glGenVertexArrays(1,&glowVao);
		else __android_log_print(ANDROID_LOG_WARN,kTag,"Quest sign halo shader unavailable: %s",error.c_str());
	}

	void InitializeSpecimenGlass()
	{
		if (localFill.specimen.w <= 0.0f) return;
		std::string error;
		const GLuint vertex = Compile(GL_VERTEX_SHADER,kGlassVertexShader.c_str(),error);
		const GLuint fragment = vertex ? Compile(GL_FRAGMENT_SHADER,kGlassFragmentShader.c_str(),error) : 0;
		if (vertex && fragment) {
			glassProgram = glCreateProgram();
			glAttachShader(glassProgram,vertex); glAttachShader(glassProgram,fragment); glLinkProgram(glassProgram);
			GLint linked = GL_FALSE; glGetProgramiv(glassProgram,GL_LINK_STATUS,&linked);
			if (linked != GL_TRUE) { glDeleteProgram(glassProgram); glassProgram = 0; }
		}
		if (vertex) glDeleteShader(vertex);
		if (fragment) glDeleteShader(fragment);
		if (glassProgram) glGenVertexArrays(1,&glassVao);
		else __android_log_print(ANDROID_LOG_WARN,kTag,"Quest specimen glass shader unavailable: %s",error.c_str());
	}

	void DrawSpecimenGlass(const glm::mat4& vpGame, glm::vec3 eyeGame, float fog, RenderCounters& counters) const
	{
		if (!glassProgram) return;
		GLboolean depthWrite = GL_TRUE;
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE);
		GLint source = 0, destination = 0;
		glGetIntegerv(GL_BLEND_SRC_RGB,&source); glGetIntegerv(GL_BLEND_DST_RGB,&destination);
		glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);
		glEnable(GL_BLEND); glBlendFunc(GL_ONE,GL_ONE); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
		glUseProgram(glassProgram);
		glUniformMatrix4fv(glGetUniformLocation(glassProgram,"uViewProjection"),1,GL_FALSE,glm::value_ptr(vpGame));
		glUniformMatrix4fv(glGetUniformLocation(glassProgram,"uModel"),1,GL_FALSE,glm::value_ptr(specimenModel));
		glUniform3fv(glGetUniformLocation(glassProgram,"uEyeGame"),1,glm::value_ptr(eyeGame));
		glUniform1f(glGetUniformLocation(glassProgram,"uFogDensity"),fog);
		glBindVertexArray(glassVao);
		glDrawArrays(GL_TRIANGLES,0,rendering::glass::kVertexCount);
		++counters.drawCalls; counters.triangles += static_cast<uint32_t>(rendering::glass::kVertexCount / 3);
		glBindVertexArray(0); glUseProgram(0);
		glBlendFunc(static_cast<GLenum>(source),static_cast<GLenum>(destination));
		glDepthMask(depthWrite);
		if (!blend) glDisable(GL_BLEND);
		if (culling) glEnable(GL_CULL_FACE);
	}

	void DrawSignGlow(const glm::mat4& vpGame, glm::vec3 eyeGame, float fog, RenderCounters& counters) const
	{
		if (!glowProgram) return;
		GLboolean depthWrite = GL_TRUE;
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE);
		GLint source = 0, destination = 0;
		glGetIntegerv(GL_BLEND_SRC_RGB,&source); glGetIntegerv(GL_BLEND_DST_RGB,&destination);
		glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);
		glEnable(GL_BLEND); glBlendFunc(GL_ONE,GL_ONE); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
		glUseProgram(glowProgram);
		glUniformMatrix4fv(glGetUniformLocation(glowProgram,"uViewProjection"),1,GL_FALSE,glm::value_ptr(vpGame));
		glUniformMatrix4fv(glGetUniformLocation(glowProgram,"uModel"),1,GL_FALSE,glm::value_ptr(signModel));
		glUniform3fv(glGetUniformLocation(glowProgram,"uEyeGame"),1,glm::value_ptr(eyeGame));
		glUniform1f(glGetUniformLocation(glowProgram,"uFogDensity"),fog);
		glUniform1f(glGetUniformLocation(glowProgram,"uLevel"),rendering::server_activity::FixtureScale(
			rendering::sign::kObjectId, rendering::server_activity::Time()));
		glBindVertexArray(glowVao);
		glDrawArrays(GL_TRIANGLES,0,6);
		++counters.drawCalls; counters.triangles += 2u;
		glBindVertexArray(0); glUseProgram(0);
		glBlendFunc(static_cast<GLenum>(source),static_cast<GLenum>(destination));
		glDepthMask(depthWrite);
		if (!blend) glDisable(GL_BLEND);
		if (culling) glEnable(GL_CULL_FACE);
	}

	void InitializeFixtures()
	{
		if (fixtureVertices.empty()) return;
		std::string error;
		const GLuint vertex = Compile(GL_VERTEX_SHADER,kFixtureVertexShader.c_str(),error);
		const GLuint fragment = vertex ? Compile(GL_FRAGMENT_SHADER,kFixtureFragmentShader.c_str(),error) : 0;
		if (vertex && fragment) {
			fixtureProgram = glCreateProgram();
			glAttachShader(fixtureProgram,vertex); glAttachShader(fixtureProgram,fragment); glLinkProgram(fixtureProgram);
			GLint linked = GL_FALSE; glGetProgramiv(fixtureProgram,GL_LINK_STATUS,&linked);
			if (linked != GL_TRUE) { glDeleteProgram(fixtureProgram); fixtureProgram = 0; }
		}
		if (vertex) glDeleteShader(vertex);
		if (fragment) glDeleteShader(fragment);
		if (!fixtureProgram) {
			__android_log_print(ANDROID_LOG_WARN,kTag,"Quest fixture geometry shader unavailable: %s",error.c_str());
			return; // still render the local wash
		}
		fixtureViewProjection = glGetUniformLocation(fixtureProgram,"uViewProjection");
		fixtureEye = glGetUniformLocation(fixtureProgram,"uEyeGame");
		fixtureFog = glGetUniformLocation(fixtureProgram,"uFogDensity");
		fixtureBoard = glGetUniformLocation(fixtureProgram,"uBoardIntensity");
		fixtureBoost = glGetUniformLocation(fixtureProgram,"uBoost");
		glGenVertexArrays(1,&fixtureVao); glGenBuffers(1,&fixtureVbo);
		glBindVertexArray(fixtureVao); glBindBuffer(GL_ARRAY_BUFFER,fixtureVbo);
		using Vertex = vr::accent::FixtureVertex;
		glBufferData(GL_ARRAY_BUFFER,fixtureVertices.size()*sizeof(Vertex),fixtureVertices.data(),GL_STATIC_DRAW);
		glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,position)));
		glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,color)));
		glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,board)));
		glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
		glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER,0);
	}

	void DrawFixtures(const glm::mat4& vpGame, glm::vec3 eyeGame, float fog, RenderCounters& counters) const
	{
		if (!fixtureProgram || fixtureVertices.empty()) return;
		glUseProgram(fixtureProgram);
		glUniformMatrix4fv(fixtureViewProjection,1,GL_FALSE,glm::value_ptr(vpGame));
		glUniform3fv(fixtureEye,1,glm::value_ptr(eyeGame));
		glUniform1f(fixtureFog,fog);
		glUniform1f(fixtureBoard,boardIntensity);
		glBindVertexArray(fixtureVao);
		const GLsizei total = static_cast<GLsizei>(fixtureVertices.size());
		glUniform1f(fixtureBoost,0.0f);
		if (exitHighlight > 0.0f && exitCount > 0) {
			if (exitFirst > 0) glDrawArrays(GL_TRIANGLES,0,exitFirst);
			if (exitFirst + exitCount < total) glDrawArrays(GL_TRIANGLES,exitFirst + exitCount,total - exitFirst - exitCount);
			glUniform1f(fixtureBoost,0.45f * exitHighlight);
			glDrawArrays(GL_TRIANGLES,exitFirst,exitCount);
			counters.drawCalls += 2;
		} else glDrawArrays(GL_TRIANGLES,0,total);
		++counters.drawCalls; counters.triangles += static_cast<uint32_t>(fixtureVertices.size()/3);
		glBindVertexArray(0); glUseProgram(0);
		DrawSignGlow(vpGame,eyeGame,fog,counters);
		DrawSpecimenGlass(vpGame,eyeGame,fog,counters);
	}

	bool InitializeMazeDecals(std::string& error)
	{
		if (mazeDecalProgram) return true;
		static constexpr char vertexSource[] = R"(#version 300 es
layout(location=0) in vec2 aPosition;
layout(location=1) in vec2 aUv;
uniform mat4 uViewProjection;
uniform mat4 uModel;
out vec2 vUv;
out vec3 vWorldPosition;
out vec3 vWorldNormal;
void main() {
	vec4 world = uModel * vec4(aPosition, 0.0, 1.0);
	vWorldPosition = world.xyz;
	vWorldNormal = normalize(mat3(uModel) * vec3(0.0, 0.0, 1.0));
	vUv = aUv;
	gl_Position = uViewProjection * world;
})";
		static constexpr char fragmentSource[] = R"(#version 300 es
precision highp float;
in vec2 vUv;
in vec3 vWorldPosition;
in vec3 vWorldNormal;
uniform sampler2D uTexture;
uniform float uOpacity;
uniform float uAmbient;
uniform int uInk;
uniform int uLightOn;
uniform vec3 uLightPosition;
uniform vec3 uLightDirection;
uniform vec3 uLightColor;
uniform vec2 uLightCone;
uniform vec3 uLightAttenuation;
out vec4 FragColor;
void main() {
	vec4 mark = texture(uTexture, vUv);
	// uInk: opaque white-background art (the puzzle 3 code): the ink becomes the alpha, as on desktop.
	if (uInk != 0) mark.a = clamp(1.0 - min(mark.r, min(mark.g, mark.b)), 0.0, 1.0);
	if (mark.a < 0.025) discard;
	float illumination = uAmbient;
	if (uLightOn != 0) {
		vec3 delta = uLightPosition - vWorldPosition;
		float distanceToLight = length(delta);
		vec3 towardLight = distanceToLight > 0.001 ? delta / distanceToLight : vec3(0.0, 0.0, 1.0);
		float cone = smoothstep(uLightCone.x, uLightCone.y, dot(normalize(vWorldPosition - uLightPosition), normalize(uLightDirection)));
		float attenuation = 1.0 / max(0.01, uLightAttenuation.x + uLightAttenuation.y * distanceToLight +
			uLightAttenuation.z * distanceToLight * distanceToLight);
		illumination += max(dot(normalize(vWorldNormal), towardLight), 0.0) * cone * attenuation * 0.65;
	}
	FragColor = vec4(mark.rgb * min(illumination * max(uLightColor, vec3(0.35)), vec3(1.0)), mark.a * uOpacity);
})";
		const GLuint vertex = Compile(GL_VERTEX_SHADER, vertexSource, error);
		const GLuint fragment = Compile(GL_FRAGMENT_SHADER, fragmentSource, error);
		if (!vertex || !fragment) { if (vertex) glDeleteShader(vertex); if (fragment) glDeleteShader(fragment); return false; }
		mazeDecalProgram = glCreateProgram();
		glAttachShader(mazeDecalProgram, vertex); glAttachShader(mazeDecalProgram, fragment);
		glLinkProgram(mazeDecalProgram);
		glDeleteShader(vertex); glDeleteShader(fragment);
		GLint linked = GL_FALSE; glGetProgramiv(mazeDecalProgram, GL_LINK_STATUS, &linked);
		if (linked != GL_TRUE) {
			std::array<char, 2048> log{}; glGetProgramInfoLog(mazeDecalProgram, static_cast<GLsizei>(log.size()), nullptr, log.data());
			error = std::string("Quest maze decal shader link: ") + log.data();
			glDeleteProgram(mazeDecalProgram); mazeDecalProgram = 0; return false;
		}
		mazeDecalInk = glGetUniformLocation(mazeDecalProgram, "uInk");
		mazeDecalViewProjection = glGetUniformLocation(mazeDecalProgram, "uViewProjection");
		mazeDecalModel = glGetUniformLocation(mazeDecalProgram, "uModel");
		mazeDecalTexture = glGetUniformLocation(mazeDecalProgram, "uTexture");
		mazeDecalOpacity = glGetUniformLocation(mazeDecalProgram, "uOpacity");
		mazeDecalAmbient = glGetUniformLocation(mazeDecalProgram, "uAmbient");
		mazeDecalLightOn = glGetUniformLocation(mazeDecalProgram, "uLightOn");
		mazeDecalLightPosition = glGetUniformLocation(mazeDecalProgram, "uLightPosition");
		mazeDecalLightDirection = glGetUniformLocation(mazeDecalProgram, "uLightDirection");
		mazeDecalLightColor = glGetUniformLocation(mazeDecalProgram, "uLightColor");
		mazeDecalLightCone = glGetUniformLocation(mazeDecalProgram, "uLightCone");
		mazeDecalLightAttenuation = glGetUniformLocation(mazeDecalProgram, "uLightAttenuation");
		const float vertices[] = {
			-1.f,-1.f,0.f,0.f, 1.f,-1.f,1.f,0.f, 1.f,1.f,1.f,1.f,
			-1.f,-1.f,0.f,0.f, 1.f,1.f,1.f,1.f, -1.f,1.f,0.f,1.f
		};
		glGenVertexArrays(1, &mazeDecalVao); glGenBuffers(1, &mazeDecalVbo);
		glBindVertexArray(mazeDecalVao); glBindBuffer(GL_ARRAY_BUFFER, mazeDecalVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr); glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float))); glEnableVertexAttribArray(1);
		glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
		return true;
	}

	void DrawMazeDecals(const glm::mat4& viewProjectionXr, const glm::mat4& gameToXr,
		const rendering::SceneLight& headlamp, const glm::vec3& attenuation, float ambient, RenderCounters& counters)
	{
		if (!mazeNavigationActive || !mazeNavRoute.valid || mazeNavRoute.plan.signs.empty() ||
			!game::nav::InsideLabyrinthFootprint(mazeNavMap, glm::vec2(mazeNavigationPosition))) return;
		float along = 0.0f, best = std::numeric_limits<float>::max(), walked = 0.0f;
		for (std::size_t i = 1; i < mazeNavRoute.route.size(); ++i) {
			const glm::vec2 a = mazeNavRoute.route[i - 1], b = mazeNavRoute.route[i], ab = b - a;
			const float length2 = glm::dot(ab, ab), length = std::sqrt(length2);
			const float t = length2 > 1e-8f ? std::clamp(glm::dot(glm::vec2(mazeNavigationPosition) - a, ab) / length2, 0.0f, 1.0f) : 0.0f;
			const float distance = glm::length(a + t * ab - glm::vec2(mazeNavigationPosition));
			if (distance < best) { best = distance; along = walked + t * length; }
			walked += length;
		}
		if (best > 8.0f) return;
		std::string error;
		if (!InitializeMazeDecals(error)) {
			__android_log_print(ANDROID_LOG_WARN, kTag, "%s", error.c_str());
			return;
		}
		if (std::any_of(mazeDecalTextures.begin(), mazeDecalTextures.end(), [](GLuint texture) { return texture == 0; })) {
			const auto root = sceneDirectory.parent_path() / "textures" / "navigation";
			for (std::size_t i = 0; i < mazeDecalTextures.size(); ++i)
				mazeDecalTextures[i] = LoadTexture(root / ("blood_arrow_0" + std::to_string(i + 1) + ".png"));
		}
		if (std::any_of(mazeDecalTextures.begin(), mazeDecalTextures.end(), [](GLuint texture) { return texture == 0; })) return;
		GLint oldProgram = 0, oldVao = 0, oldActive = 0, oldTexture = 0, oldDepthFunc = GL_LESS;
		GLfloat oldOffsetFactor = 0.0f, oldOffsetUnits = 0.0f;
		const GLboolean oldOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
		glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive); glGetIntegerv(GL_DEPTH_FUNC, &oldDepthFunc);
		glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &oldOffsetFactor); glGetFloatv(GL_POLYGON_OFFSET_UNITS, &oldOffsetUnits);
		glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
		{
			rendering::WindowGlassPass pass;
			glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -1.0f); glDepthFunc(GL_LEQUAL);
			glUseProgram(mazeDecalProgram); glBindVertexArray(mazeDecalVao);
			glUniformMatrix4fv(mazeDecalViewProjection, 1, GL_FALSE, glm::value_ptr(viewProjectionXr));
			glUniform1i(mazeDecalTexture, 0); glUniform1f(mazeDecalAmbient, std::clamp(ambient, 0.55f, 0.75f));
			const bool lightOn = headlamp.on;
			const glm::vec3 lightPosition = glm::vec3(gameToXr * glm::vec4(glm::vec3(headlamp.position), 1.0f));
			glm::vec3 lightDirection = glm::mat3(gameToXr) * headlamp.spotDirection;
			if (glm::length(lightDirection) > 1e-4f) lightDirection = glm::normalize(lightDirection);
			else lightDirection = glm::vec3(0.0f, -1.0f, 0.0f);
			glUniform1i(mazeDecalLightOn, lightOn ? GL_TRUE : GL_FALSE);
			glUniform3fv(mazeDecalLightPosition, 1, glm::value_ptr(lightPosition));
			glUniform3fv(mazeDecalLightDirection, 1, glm::value_ptr(lightDirection));
			glUniform3fv(mazeDecalLightColor, 1, glm::value_ptr(glm::vec3(headlamp.diffuse)));
			glUniform2f(mazeDecalLightCone, headlamp.spotCosCutoff, headlamp.spotInnerCosCutoff);
			glUniform3fv(mazeDecalLightAttenuation, 1, glm::value_ptr(attenuation));
			const float total = game::nav::PathLength(mazeNavRoute.route);
			for (const auto& sign : mazeNavRoute.plan.signs) {
				const float ahead = sign.routeS - along;
				if (total - along < 2.5f || ahead <= -1.0f || ahead >= 18.0f) continue;
				rendering::NavSignDraw draw;
				draw.position = sign.position; draw.right = sign.right; draw.normal = sign.normal;
				draw.arrowAngle = sign.arrowAngle; draw.halfSize = 0.18f + 0.03f * static_cast<float>(sign.variant);
				const glm::mat4 model = gameToXr * rendering::NavSignModel(draw);
				glUniformMatrix4fv(mazeDecalModel, 1, GL_FALSE, glm::value_ptr(model));
				glUniform1f(mazeDecalOpacity, 1.0f);
				glBindTexture(GL_TEXTURE_2D, mazeDecalTextures[sign.variant % mazeDecalTextures.size()]);
				glDrawArrays(GL_TRIANGLES, 0, 6); ++counters.drawCalls; ++counters.textureBinds; counters.triangles += 2;
			}
		}
		glDepthFunc(static_cast<GLenum>(oldDepthFunc)); glPolygonOffset(oldOffsetFactor, oldOffsetUnits);
		if (!oldOffset) glDisable(GL_POLYGON_OFFSET_FILL);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(oldTexture)); glActiveTexture(static_cast<GLenum>(oldActive));
		glBindVertexArray(static_cast<GLuint>(oldVao)); glUseProgram(static_cast<GLuint>(oldProgram));
	}

	// V7.2: Quest used to draw the stain and the code as ordinary opaque OBJs, ignoring the puzzle's runtime
	// opacity: the blood never faded and the white-background code PNG z-fought with it. Same decal pass
	// as desktop: ink-masked code first, then the stain, both blended without writing depth.
	void DrawStainDecals(const glm::mat4& viewProjectionXr, const glm::mat4& gameToXr,
		const rendering::SceneLight& headlamp, const glm::vec3& attenuation, float ambient, RenderCounters& counters)
	{
		const auto visible = [](const StainDecal& d) { return d.texture != 0 && d.opacity > 0.002f; };
		if (std::none_of(stainDecals.begin(), stainDecals.end(), visible)) return;
		std::string error;
		if (!InitializeMazeDecals(error)) { __android_log_print(ANDROID_LOG_WARN, kTag, "%s", error.c_str()); return; }
		GLint oldProgram = 0, oldVao = 0, oldActive = 0, oldTexture = 0, oldDepthFunc = GL_LESS;
		GLfloat oldOffsetFactor = 0.0f, oldOffsetUnits = 0.0f;
		const GLboolean oldOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
		glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive); glGetIntegerv(GL_DEPTH_FUNC, &oldDepthFunc);
		glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &oldOffsetFactor); glGetFloatv(GL_POLYGON_OFFSET_UNITS, &oldOffsetUnits);
		glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
		{
			rendering::WindowGlassPass pass;
			glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.0f, -2.0f); glDepthFunc(GL_LEQUAL);
			glUseProgram(mazeDecalProgram); glBindVertexArray(mazeDecalVao);
			glUniformMatrix4fv(mazeDecalViewProjection, 1, GL_FALSE, glm::value_ptr(viewProjectionXr));
			glUniform1i(mazeDecalTexture, 0); glUniform1f(mazeDecalAmbient, std::clamp(ambient, 0.55f, 0.75f));
			const glm::vec3 lightPosition = glm::vec3(gameToXr * glm::vec4(glm::vec3(headlamp.position), 1.0f));
			glm::vec3 lightDirection = glm::mat3(gameToXr) * headlamp.spotDirection;
			if (glm::length(lightDirection) > 1e-4f) lightDirection = glm::normalize(lightDirection);
			else lightDirection = glm::vec3(0.0f, -1.0f, 0.0f);
			glUniform1i(mazeDecalLightOn, headlamp.on ? GL_TRUE : GL_FALSE);
			glUniform3fv(mazeDecalLightPosition, 1, glm::value_ptr(lightPosition));
			glUniform3fv(mazeDecalLightDirection, 1, glm::value_ptr(lightDirection));
			glUniform3fv(mazeDecalLightColor, 1, glm::value_ptr(glm::vec3(headlamp.diffuse)));
			glUniform2f(mazeDecalLightCone, headlamp.spotCosCutoff, headlamp.spotInnerCosCutoff);
			glUniform3fv(mazeDecalLightAttenuation, 1, glm::value_ptr(attenuation));
			for (const StainDecal& decal : stainDecals) {
				if (!visible(decal)) continue;
				glUniformMatrix4fv(mazeDecalModel, 1, GL_FALSE, glm::value_ptr(decal.model));
				glUniform1i(mazeDecalInk, decal.ink ? 1 : 0);
				glUniform1f(mazeDecalOpacity, std::min(decal.opacity, 1.0f));
				glBindTexture(GL_TEXTURE_2D, decal.texture);
				glDrawArrays(GL_TRIANGLES, 0, 6); ++counters.drawCalls; ++counters.textureBinds; counters.triangles += 2;
			}
			glUniform1i(mazeDecalInk, 0);
		}
		glDepthFunc(static_cast<GLenum>(oldDepthFunc)); glPolygonOffset(oldOffsetFactor, oldOffsetUnits);
		if (!oldOffset) glDisable(GL_POLYGON_OFFSET_FILL);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(oldTexture)); glActiveTexture(static_cast<GLenum>(oldActive));
		glBindVertexArray(static_cast<GLuint>(oldVao)); glUseProgram(static_cast<GLuint>(oldProgram));
	}

	void DestroyGpu()
	{
		for (auto& [key, obj] : models) {
			(void)key;
			for (Batch& batch : obj.batches) {
				if (batch.vao) glDeleteVertexArrays(1, &batch.vao);
				if (batch.vbo) glDeleteBuffers(1, &batch.vbo);
			}
		}
		for (auto& [key, name] : textures) { (void)key; if (name) glDeleteTextures(1, &name); }
		for (auto& [image, name] : glbTextures) { (void)image; if (name) glDeleteTextures(1, &name); }
		for (auto& [primitive, gpu] : glbPrimitives) {
			(void)primitive;
			if (gpu.vao) glDeleteVertexArrays(1, &gpu.vao);
			if (gpu.vbo) glDeleteBuffers(1, &gpu.vbo);
			if (gpu.ebo) glDeleteBuffers(1, &gpu.ebo);
		}
		if (fixtureVao) glDeleteVertexArrays(1,&fixtureVao);
		if (fixtureVbo) glDeleteBuffers(1,&fixtureVbo);
		if (fixtureProgram) glDeleteProgram(fixtureProgram);
		if (glowVao) glDeleteVertexArrays(1,&glowVao);
		if (glowProgram) glDeleteProgram(glowProgram);
		if (glassVao) glDeleteVertexArrays(1,&glassVao);
		if (glassProgram) glDeleteProgram(glassProgram);
		if (dustVao) glDeleteVertexArrays(1, &dustVao);
		if (dustVbo) glDeleteBuffers(1, &dustVbo);
		if (dustProgram) glDeleteProgram(dustProgram);
		victoryFx.Release();
		if (mazeDecalVao) glDeleteVertexArrays(1, &mazeDecalVao);
		if (mazeDecalVbo) glDeleteBuffers(1, &mazeDecalVbo);
		if (mazeDecalProgram) glDeleteProgram(mazeDecalProgram);
		mazeDecalVao = mazeDecalVbo = mazeDecalProgram = 0;
		headlampShadow.Destroy();
		if (program) glDeleteProgram(program);
		models.clear(); textures.clear(); glbTextures.clear(); glbPrimitives.clear(); program = 0;
	}

	glm::mat4 gameToXr_{1.0f};
};

QuestSceneRenderer::QuestSceneRenderer() = default;
QuestSceneRenderer::~QuestSceneRenderer() { Release(); }

bool QuestSceneRenderer::Load(const std::filesystem::path& scenePath, std::string& error)
{
	if (loaded_) { error = "Quest scene renderer is already loaded"; return false; }
	const auto loadStart = PerfClock::now();
	auto impl = std::make_unique<Impl>();
	std::string shaderError;
	const GLuint vertex = Compile(GL_VERTEX_SHADER, kVertexShader, shaderError);
	if (!vertex) { error = "Quest scene vertex shader: " + shaderError; return false; }
	const GLuint fragment = Compile(GL_FRAGMENT_SHADER, kQuestFragmentShader, shaderError);
	if (!fragment) { glDeleteShader(vertex); error = "Quest scene fragment shader: " + shaderError; return false; }
	impl->program = glCreateProgram();
	glAttachShader(impl->program, vertex); glAttachShader(impl->program, fragment); glLinkProgram(impl->program);
	glDeleteShader(vertex); glDeleteShader(fragment);
	GLint linked = GL_FALSE;
	glGetProgramiv(impl->program, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) {
		std::array<char, 2048> log{}; glGetProgramInfoLog(impl->program, static_cast<GLsizei>(log.size()), nullptr, log.data());
		error = std::string("Quest scene shader link: ") + log.data(); glDeleteProgram(impl->program); return false;
	}
	impl->viewProjection = glGetUniformLocation(impl->program, "uViewProjection");
	impl->shadowMap = glGetUniformLocation(impl->program, "uFlashlightShadowMap");
	impl->shadowVP = glGetUniformLocation(impl->program, "uFlashlightShadowVP");
	impl->model = glGetUniformLocation(impl->program, "uModel");
	impl->color = glGetUniformLocation(impl->program, "uBaseColor");
	impl->texture = glGetUniformLocation(impl->program, "uTexture");
	impl->hasTexture = glGetUniformLocation(impl->program, "uHasTexture");
	impl->normalTexture = glGetUniformLocation(impl->program, "uNormalMap");
	impl->hasNormalMap = glGetUniformLocation(impl->program, "uHasNormalMap");
	impl->normalMapStrength = glGetUniformLocation(impl->program, "uNormalMapStrength");
	impl->worldTiling = glGetUniformLocation(impl->program, "uWorldTiling");
	impl->infection = Impl::QueryInfection(impl->program);
	impl->tileSize = glGetUniformLocation(impl->program, "uTileSize");
	impl->xrToGame = glGetUniformLocation(impl->program, "uXrToGame");
	impl->lightCount = glGetUniformLocation(impl->program, "uLightCount");
	impl->cameraPosition = glGetUniformLocation(impl->program, "uCameraPosition");
	impl->hintFlat = glGetUniformLocation(impl->program, "uHintFlat");
	impl->hintLamp = glGetUniformLocation(impl->program, "uHintLamp");
	impl->fogDensity = glGetUniformLocation(impl->program, "uFogDensity");
	impl->directScale = glGetUniformLocation(impl->program, "uDirectScale");
	impl->ambientBase = glGetUniformLocation(impl->program, "uAmbientBase");
	impl->exposure = glGetUniformLocation(impl->program, "uExposure");
	impl->clueLight = glGetUniformLocation(impl->program, "uQuestClueLight");
	impl->accent = Impl::AccentUniforms(impl->program);
	impl->indirectIntensity = glGetUniformLocation(impl->program, "uIndirectIntensity");
	impl->indirectFloorColor = glGetUniformLocation(impl->program, "uIndirectFloorColor");
	impl->indirectSkyColor = glGetUniformLocation(impl->program, "uIndirectSkyColor");
	impl->materialEmission = glGetUniformLocation(impl->program, "uMaterialEmission");
	for (int i = 0; i < kMaxLights; ++i) {
		const std::string positionName = "uLightPosition[" + std::to_string(i) + "]";
		const std::string colorName = "uLightColor[" + std::to_string(i) + "]";
		impl->lightPositions[static_cast<std::size_t>(i)] = glGetUniformLocation(impl->program, positionName.c_str());
		impl->lightColors[static_cast<std::size_t>(i)] = glGetUniformLocation(impl->program, colorName.c_str());
		const std::string spotName = "uLightSpot[" + std::to_string(i) + "]";
		const std::string attenuationName = "uLightAttenuation[" + std::to_string(i) + "]";
		impl->lightSpots[static_cast<std::size_t>(i)] = glGetUniformLocation(impl->program, spotName.c_str());
		impl->lightAttenuations[static_cast<std::size_t>(i)] = glGetUniformLocation(impl->program, attenuationName.c_str());
	}

	// Shared desktop shader: phong_shdrML.{vert,frag} are compiled from the SAME files the desktop uses
	// (only a GLES preamble, attribute locations and a gamma wrapper are added in memory).
	{
		const auto readShader = [&](const char* name) {
			std::ifstream file(scenePath.parent_path().parent_path() / "shaders" / name, std::ios::binary);
			std::ostringstream text; text << file.rdbuf(); return text.str();
		};
		// Area-lamp soft-shadow samples: desktop uses 4, Quest defaults to fewer (see kDefaultAreaSamples).
		char samples[PROP_VALUE_MAX] = {};
		const int areaSamples = __system_property_get("debug.escapetheuab.areasamples", samples) > 0 ? std::clamp(std::atoi(samples), 1, 4) : kDefaultAreaSamples;
		__android_log_print(ANDROID_LOG_INFO, kTag, "Shared shader profile: %d area-light sample(s) per lamp", areaSamples);
		// A/B switch for the headset parity check: adb shell setprop debug.escapetheuab.bakedlighting 0 (default: on).
		char bakedProp[PROP_VALUE_MAX] = {};
		const bool wantBaked = !(__system_property_get("debug.escapetheuab.bakedlighting", bakedProp) > 0 && bakedProp[0] == '0');
		const std::string vertexText = readShader("phong_shdrML.vert"), fragmentText = readShader("phong_shdrML.frag");
		// First try the baked-lighting variant; if it does not compile/link on this driver, fall back to the exact text
		// (identical to the pre-grid shader) instead of losing the shared shader altogether.
		for (int attempt = 0; attempt < (wantBaked ? 2 : 1) && !impl->phong.program; ++attempt) {
		const bool baked = wantBaked && attempt == 0;
		const auto patchedVertex = rendering::gles::PatchPhongVertex(vertexText);
		const auto patchedFragment = rendering::gles::PatchPhongFragment(fragmentText, kQuestFragmentShader, {areaSamples, baked});
		if (!patchedVertex.ok() || !patchedFragment.ok()) {
			// Empty sources (not packaged) or an anchor that stopped matching after a shader edit: say which one.
			for (const auto& anchor : patchedVertex.failedAnchors) __android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: anchor not found: %s", anchor.c_str());
			for (const auto& anchor : patchedFragment.failedAnchors) __android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: anchor not found: %s", anchor.c_str());
			__android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: phong_shdrML sources are not in the bundle or do not match the GLES patch; using the Quest shader");
			break;
		}
		const std::string& vertexSource = patchedVertex.text;
		const std::string& fragmentSource = patchedFragment.text;
		{
			std::string vertexError, fragmentError;
			const GLuint v = Compile(GL_VERTEX_SHADER, vertexSource.c_str(), vertexError);
			const GLuint f = Compile(GL_FRAGMENT_SHADER, fragmentSource.c_str(), fragmentError);
			if (!v || !f) {
				__android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: compile failed (vertex: %s | fragment: %s)", vertexError.substr(0, 300).c_str(), fragmentError.substr(0, 500).c_str());
				if (v) glDeleteShader(v);
				if (f) glDeleteShader(f);
			} else {
				auto& ph = impl->phong;
				ph.program = glCreateProgram();
				glAttachShader(ph.program, v); glAttachShader(ph.program, f); glLinkProgram(ph.program);
				glDeleteShader(v); glDeleteShader(f);
				GLint linked = GL_FALSE;
				glGetProgramiv(ph.program, GL_LINK_STATUS, &linked);
				if (linked != GL_TRUE) {
					char log[600]{}; glGetProgramInfoLog(ph.program, sizeof(log), nullptr, log);
					__android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: link failed: %s", log);
					glDeleteProgram(ph.program); ph.program = 0;
				} else {
					const auto U = [&](const std::string& name) { return glGetUniformLocation(ph.program, name.c_str()); };
					ph.shadowMap = U("uFlashlightShadowMap"); ph.shadowVP = U("uFlashlightShadowVP"); ph.shadowEnabled = U("uFlashlightShadowEnabled");
					ph.inverseView = U("uInverseView"); ph.projection = U("projectionMatrix"); ph.view = U("viewMatrix"); ph.model = U("modelMatrix"); ph.hintFlat = U("uHintFlat"); ph.hintLamp = U("uHintLamp"); ph.texture0 = U("texture0");
					ph.textur = U("textur"); ph.flagInvertY = U("flag_invert_y"); ph.worldTiling = U("uWorldTiling"); ph.worldTileSize = U("uWorldTileSize");
					ph.infection = Impl::QueryInfection(ph.program);
					ph.normalMap = U("uNormalMap"); ph.hasNormalMap = U("uHasNormalMap");
					ph.normalMapStrength = U("uNormalMapStrength");
					ph.fixedLight = U("fixedLight"); ph.swMaterial = U("sw_material"); ph.swIntensity = U("sw_intensity"); ph.ambient = U("LightModelAmbient");
					ph.materialEmissionFlag = U("uMaterialEmission"); ph.modulate = U("modulate");
					ph.matEmission = U("material.emission"); ph.matAmbient = U("material.ambient"); ph.matDiffuse = U("material.diffuse");
					ph.matSpecular = U("material.specular"); ph.matShininess = U("material.shininess");
					ph.dirtStrength = U("uDirtStrength"); ph.dirtScale = U("uDirtScale"); ph.dirtSeed = U("uDirtSeed"); ph.lampScale = U("uLampEmissionScale"); ph.textureEmission = U("uTextureEmission"); ph.clueLight = U("uQuestClueLight"); ph.accent = Impl::AccentUniforms(ph.program);
					for (int i = 0; i < kMaxLights; ++i) {
						const std::string prefix = "LightSource[" + std::to_string(i) + "].";
						auto& l = ph.lights[i];
						l.on = U(prefix + "sw_light"); l.position = U(prefix + "position"); l.diffuse = U(prefix + "diffuse"); l.specular = U(prefix + "specular");
						l.attenuation = U(prefix + "attenuation"); l.restricted = U(prefix + "restricted"); l.spotDirection = U(prefix + "spotDirection");
						l.spotCos = U(prefix + "spotCosCutoff"); l.spotInner = U(prefix + "spotInnerCosCutoff"); l.spotExp = U(prefix + "spotExponent");
						l.area = U(prefix + "areaSource"); l.axisU = U(prefix + "areaAxisU"); l.axisV = U(prefix + "areaAxisV"); l.halfSize = U(prefix + "areaHalfSize");
					}
					// Occluder block: bound to a zeroed buffer (count 0) until the shared occluder builder is wired.
					const GLuint block = glGetUniformBlockIndex(ph.program, "PhongOccludersBlock");
					if (block != GL_INVALID_INDEX) {
						GLint blockSize = 0;
						glGetActiveUniformBlockiv(ph.program, block, GL_UNIFORM_BLOCK_DATA_SIZE, &blockSize);
						std::vector<unsigned char> zeros(static_cast<std::size_t>(std::max(blockSize, 16)), 0);
						glGenBuffers(1, &ph.zeroBlock);
						glBindBuffer(GL_UNIFORM_BUFFER, ph.zeroBlock);
						glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(zeros.size()), zeros.data(), GL_STATIC_DRAW);
						glBindBufferBase(GL_UNIFORM_BUFFER, 0, ph.zeroBlock);
						glUniformBlockBinding(ph.program, block, 0);
						glBindBuffer(GL_UNIFORM_BUFFER, 0);
					}
					ph.ready = glGetError() == GL_NO_ERROR;
					__android_log_print(ANDROID_LOG_INFO, kTag, "Shared shader: phong_shdrML %s on GLES (%s)", ph.ready ? "READY" : "linked with GL errors", baked ? "baked-lighting variant" : "exact lighting");
					if (baked && !ph.ready) {
						// The baked variant linked but left GL errors: discard it and let the next attempt build the exact text.
						glDeleteProgram(ph.program); ph.program = 0;
						if (ph.zeroBlock) { glDeleteBuffers(1, &ph.zeroBlock); ph.zeroBlock = 0; }
						__android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: baked-lighting variant discarded, retrying exact lighting");
					} else {
						impl->bakedVariant = baked;
						if (baked && ph.ready) impl->bakedGl.Initialize(ph.program);   // sampler units + uBakedLighting = false
					}
				}
			}
		}
		}
	}

	SceneData loadedScene;
	if (!LoadSceneDataJson(scenePath, loadedScene, error)) { impl->DestroyGpu(); return false; }
	impl->sceneDirectory = scenePath.parent_path();
	for (const SceneObject& object : loadedScene.objetos) {
		const auto modelPath = (impl->sceneDirectory / object.modelo).lexically_normal();
		const std::string key = modelPath.string();
		if (!impl->models.contains(key)) {
			ObjModel model;
			if (!LoadObj(modelPath, model, error)) { impl->DestroyGpu(); return false; }
			impl->models.emplace(key, std::move(model));
		}
		// Lamps are collected from the shared desktop profile below.
	}
	// Las expresiones comparten los recursos oficiales con escritorio.
	{
		const auto facesDirectory = (impl->sceneDirectory / ".." / "models" / "hirity").lexically_normal();
		int loadedFaces = 0;
		for (int index = 0; index < 13; ++index) {
			char name[32];
			std::snprintf(name, sizeof(name), "face_%02d.obj", index);
			const auto path = facesDirectory / name;
			std::error_code ec;
			if (!std::filesystem::is_regular_file(path, ec)) continue;
			ObjModel model; std::string faceError;
			if (!LoadObj(path, model, faceError)) {
				__android_log_print(ANDROID_LOG_WARN, kTag, "Hirity face %d not loaded: %s", index, faceError.c_str());
				continue;
			}
			impl->models.emplace("hirity/" + std::to_string(index), std::move(model));
			++loadedFaces;
		}
		hirityFacesLoaded_ = loadedFaces == 13;
		__android_log_print(ANDROID_LOG_INFO, kTag, "Hirity: face models %d/13 loaded", loadedFaces);
	}
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest load perf: scene JSON + %zu OBJ models parsed at %.0f ms",
		impl->models.size(), MsBetween(loadStart, PerfClock::now()));
	for (const SceneAnimatedObject& object : loadedScene.animados) {
		const auto modelPath = (impl->sceneDirectory / object.modelo).lexically_normal();
		if (!glb::AddAnimatedObject(animated_, object.id, modelPath.string(), object.position, object.yawDegrees, error)) {
			impl->DestroyGpu(); glb::ClearAnimatedScene(animated_); return false;
		}
		if (!object.animation.empty()) {
			auto* instance = glb::FindAnimatedObject(animated_, object.id);
			if (!instance || !glb::SelectAnimation(*instance, object.animation, error)) {
				impl->DestroyGpu(); glb::ClearAnimatedScene(animated_); return false;
			}
		}
	}
	for (const auto& door : animated_.objetos) {
		const auto surface = rendering::accent::DoorSurface(door);
		if (surface.Valid()) {
			impl->doorAccents.emplace(door.id,surface);
			const int first = static_cast<int>(impl->fixtureVertices.size());
			vr::accent::AppendFixtures(impl->fixtureVertices,surface);
			if (door.id == game::help::kClassroomExitDoorId) {
				impl->exitFirst = first;
				impl->exitCount = static_cast<int>(impl->fixtureVertices.size()) - first;
			}
		}
	}
	for (auto& [path, model] : animated_.modelos) {
		(void)path;
		for (glb::GlbMesh& mesh : model.mallas) for (glb::GlbPrimitive& primitive : mesh.primitivas) {
			if (primitive.posiciones.empty() || primitive.indices.empty()) continue;
			GpuGlbPrimitive gpu;
			std::vector<float> vertices;
			vertices.reserve(primitive.posiciones.size() * 8);
			for (std::size_t i = 0; i < primitive.posiciones.size(); ++i) {
				const auto& p = primitive.posiciones[i]; const auto& n = primitive.normales[i];
				gpu.bounds.Add(p);
				const glm::vec2 uv = i < primitive.texcoords.size() ? primitive.texcoords[i] : glm::vec2(0.0f);
				vertices.insert(vertices.end(), {p.x,p.y,p.z,n.x,n.y,n.z,uv.x,uv.y});
			}
			gpu.indexCount = static_cast<GLsizei>(primitive.indices.size());
			gpu.color = primitive.colorBase;
			if (primitive.baseColorImageIndex >= 0 &&
				primitive.baseColorImageIndex < static_cast<int>(model.imagenes.size()))
				gpu.texture = impl->LoadGlbTexture(model.imagenes[static_cast<std::size_t>(primitive.baseColorImageIndex)]);
			glGenVertexArrays(1, &gpu.vao); glGenBuffers(1, &gpu.vbo); glGenBuffers(1, &gpu.ebo);
			glBindVertexArray(gpu.vao); glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
			glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)), vertices.data(), GL_STATIC_DRAW);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ebo);
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(primitive.indices.size() * sizeof(unsigned int)), primitive.indices.data(), GL_STATIC_DRAW);
			glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), nullptr);
			glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
			glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), reinterpret_cast<void*>(6 * sizeof(float)));
			glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
			impl->glbPrimitives.emplace(&primitive, gpu);
		}
	}

	// Decode/upload OBJ and scene-override textures while loading, before the first
	// compositor frame. LoadTexture also caches failures, so a missing file cannot
	// trigger synchronous filesystem/image work again on every eye and frame.
	{
		std::vector<std::filesystem::path> texturePaths;
		std::vector<std::filesystem::path> normalTexturePaths;
		for (const auto& [path, model] : impl->models) {
			(void)path;
			for (const Batch& batch : model.batches)
				if (!batch.texture.empty()) texturePaths.push_back(batch.texture);
		}
		for (const SceneObject& object : loadedScene.objetos)
			if (object.material.presente && !object.material.textura.empty())
				texturePaths.push_back((impl->sceneDirectory / object.material.textura).lexically_normal());
		for (const SceneObject& object : loadedScene.objetos)
			if (object.material.presente && !object.material.texturaNormal.empty())
				normalTexturePaths.push_back((impl->sceneDirectory / object.material.texturaNormal).lexically_normal());
		for (int variant = 1; variant <= 4; ++variant)
			texturePaths.push_back(impl->sceneDirectory.parent_path() / "textures" / "navigation" /
				("blood_arrow_0" + std::to_string(variant) + ".png"));
		impl->PreloadTextures(texturePaths);
		impl->PreloadTextures(normalTexturePaths, false);
	}
	const auto loadedTextureCount = std::count_if(impl->textures.begin(), impl->textures.end(),
		[](const auto& entry) { return entry.second != 0; });
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest GLES OBJ textures preloaded: %zu ready, %zu failed",
		loadedTextureCount, impl->textures.size() - loadedTextureCount);
	__android_log_print(ANDROID_LOG_INFO, kTag,
		"Quest load perf: textures %.1f MB GPU (RGBA8+mips, max %d px), decode %.0f ms (CPU sum over %zu threads), upload %.0f ms, total Load %.0f ms",
		impl->textureBytes / 1048576.0, kMaxTextureSize, impl->textureDecodeMs, kDecodeThreads, impl->textureUploadMs, MsBetween(loadStart, PerfClock::now()));

	std::size_t clueBatches = 0;
	for (auto& [path, model] : impl->models) {
		(void)path;
		for (Batch& batch : model.batches) {
			if (!batch.texture.empty()) batch.textureName = impl->LoadTexture(batch.texture);
			batch.clueLight = batch.textureName ? vr::clues::Readability(batch.texture, batch.materialName) : 0.0f;
			batch.clueCeiling = batch.textureName ? vr::clues::BrightnessLimit(batch.texture,batch.materialName) : 0.0f;
			if (batch.clueLight > 0.0f) ++clueBatches;
		}
	}
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest printed clue surfaces: %zu textured batches with local readability floor", clueBatches);
	for (std::size_t i = 0; i < loadedScene.objetos.size(); ++i) {
		const SceneObject& object = loadedScene.objetos[i];
		const auto found = impl->models.find(((impl->sceneDirectory / object.modelo).lexically_normal()).string());
		if (found == impl->models.end()) continue;
		const bool hasOverride = object.material.presente && !object.material.textura.empty();
		const GLuint overrideTexture = hasOverride
			? impl->LoadTexture((impl->sceneDirectory / object.material.textura).lexically_normal()) : 0;
		const bool hasNormalOverride = object.material.presente && !object.material.texturaNormal.empty();
		const GLuint overrideNormalTexture = hasNormalOverride
			? impl->LoadTexture((impl->sceneDirectory / object.material.texturaNormal).lexically_normal(), false) : 0;
		if (IsMazeWall(object.id)) { SetAnisotropy(overrideTexture, 8.0f); SetAnisotropy(overrideNormalTexture, 8.0f); }
		Impl::DrawItem item{&found->second, i, overrideTexture, hasOverride, overrideNormalTexture, {}, {}, {}};
		if (object.id == rendering::sign::kObjectId) { impl->signModel = ObjectMatrix(object); impl->hasSign = true; }
		if (object.id == rendering::localfill::kSpecimenId) impl->specimenModel = ObjectMatrix(object);
		if (object.id == "obj_pizarra") {
			const glm::mat4 matrix = ObjectMatrix(object);
			vr::accent::Bounds bounds(glm::mat3(matrix) * glm::vec3(-1,0,0));
			for (const auto& batch : item.model->batches)
				for (const auto& vertex : batch.vertices) bounds.Include(glm::vec3(matrix * glm::vec4(vertex.position,1)));
			item.accent = bounds.Finish(false);
			vr::accent::AppendFixtures(impl->fixtureVertices,item.accent);
		}
		if (object.id == "hiriti")
			for (int variant = 0; variant < 13; ++variant) {
				const auto face = impl->models.find("hirity/" + std::to_string(variant));
				if (face != impl->models.end()) item.hirityFaces[static_cast<std::size_t>(variant)] = &face->second;
			}
		if (object.pared.presente && !object.pared.aperturas.empty()) {
			std::vector<SceneWallSection> sections;
			std::string wallError;
			if (GenerateWallSections(glm::abs(object.escala), object.pared.aperturas, sections, wallError)) {
				const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), glm::radians(object.eulerRotation.z), glm::vec3(0, 0, 1));
				for (const SceneWallSection& section : sections) {
					glm::mat4 m = glm::translate(glm::mat4(1.0f), object.position + glm::vec3(turn * glm::vec4(section.centroLocal, 0.0f)));
					m = glm::rotate(m, glm::radians(object.eulerRotation.z), glm::vec3(0, 0, 1));
					item.sectionMatrices.push_back(glm::scale(m, section.mitad));
				}
				__android_log_print(ANDROID_LOG_INFO, kTag, "Quest wall '%s': %zu apertures -> %zu sections",
					object.id.c_str(), object.pared.aperturas.size(), sections.size());
			} else {
				__android_log_print(ANDROID_LOG_WARN, kTag, "Quest wall '%s' invalid, drawn solid: %s", object.id.c_str(), wallError.c_str());
			}
		}
		impl->drawItems.push_back(std::move(item));
	}

	impl->InitializeFixtures();
	impl->InitializeSignGlow();
	impl->localFill = rendering::localfill::FromScene(loadedScene.objetos);
	impl->InitializeSpecimenGlass();
	__android_log_print(ANDROID_LOG_INFO,kTag,"Quest accent fixtures: %zu doors, %zu lamp housings",
		impl->doorAccents.size(),impl->fixtureVertices.size()/72);
	impl->lighting = rendering::LightingFromScene(loadedScene);
	// The scene already stores the intended direct-light exposure (0.56 in the current laboratory).
	impl->lighting.directLightScale = loadedScene.directSceneLightScale;
	impl->sceneLights = rendering::BuildSceneLights(loadedScene.objetos, true);
	impl->hasCorridorSpill = rendering::CorridorSpillLamp(loadedScene.objetos, true, impl->corridorSpill);
	for (const auto& light : impl->sceneLights) {
		impl->lights.push_back({glm::vec3(light.position), glm::vec3(light.diffuse),
			light.spotDirection, light.attenuation, light.spotCosCutoff, light.spotInnerCosCutoff});
	}
	if (impl->hasCorridorSpill) // native shader: one more entry after the slotted lamps
		impl->lights.push_back({glm::vec3(impl->corridorSpill.position), glm::vec3(impl->corridorSpill.diffuse),
			impl->corridorSpill.spotDirection, impl->corridorSpill.attenuation, impl->corridorSpill.spotCosCutoff,
			impl->corridorSpill.spotInnerCosCutoff});
	for (std::size_t i = 0; i < impl->sceneLights.size() && i < impl->dustEmitters.size(); ++i) {
		const auto& light = impl->sceneLights[i];
		const float length = glm::length(light.spotDirection);
		if (!light.on || !std::isfinite(length) || length < 0.01f) continue;
		glm::vec3 u = light.areaAxisU, v = light.areaAxisV;
		if (!light.areaSource) {
			const glm::vec3 helper = std::abs(light.spotDirection.z) > 0.9f ? glm::vec3(0,1,0) : glm::vec3(0,0,1);
			u = glm::normalize(glm::cross(light.spotDirection, helper));
			v = glm::normalize(glm::cross(light.spotDirection, u));
		}
		impl->dustEmitters[impl->dustEmitterCount++] = {glm::vec3(light.position), light.spotDirection,
			glm::vec3(light.diffuse), u, v, light.areaSource ? light.areaHalfSize : glm::vec2(0),
			rendering::kFirstSceneLightSlot + static_cast<int>(i)};
	}
	impl->InitializeDust();
	__android_log_print(ANDROID_LOG_INFO, kTag,
		"Quest atmosphere: %zu lamps, directScale=%.2f, indirect=%.2f, fog=%.3f",
		impl->lights.size(), impl->lighting.directLightScale, impl->lighting.indirectIntensity, impl->lighting.fogDensity);
	// Maze lift and capsule glow (LocalFill.h): fixed after load, for the native and the shared shader.
	for (const GLuint program : {impl->program, impl->phong.ready ? impl->phong.program : 0u}) {
		if (!program) continue;
		glUseProgram(program);
		glUniform1f(glGetUniformLocation(program, "uMazeFill"), impl->localFill.maze);
		glUniform4fv(glGetUniformLocation(program, "uMazeFillRect"), 1, rendering::localfill::kMazeRect);
		glUniform4f(glGetUniformLocation(program, "uSpecimenFill"), impl->localFill.specimen.x,
			impl->localFill.specimen.y, impl->localFill.specimen.z, impl->localFill.specimen.w);
		glUseProgram(0);
	}
	if (impl->phong.ready) {
		auto& ph = impl->phong;
		glUseProgram(ph.program);
		const auto& g = impl->lighting;
		glUniform1i(ph.fixedLight, GL_TRUE);
		glUniform1i(ph.swMaterial, GL_TRUE);
		glUniform4i(ph.swIntensity, 1, 1, 1, 1);
		glUniform1i(ph.modulate, GL_TRUE);
		glUniform1i(ph.flagInvertY, GL_FALSE);
		glUniform1i(ph.texture0, 0);
		glUniform4f(ph.ambient, g.ambient.r, g.ambient.g, g.ambient.b, g.ambient.a);
		const auto set1f = [&](const char* name, float v) { glUniform1f(glGetUniformLocation(ph.program, name), v); };
		set1f("uIndirectIntensity", g.indirectIntensity); set1f("uIndirectAmbientBase", g.indirectAmbientBase); set1f("uSceneDirectScale", g.directLightScale);
		set1f("uFogDensity", g.fogDensity); set1f("uTextureEmission", 0.0f);
		glUniform3f(glGetUniformLocation(ph.program, "uIndirectFloorColor"), g.indirectFloorColor.r, g.indirectFloorColor.g, g.indirectFloorColor.b);
		glUniform3f(glGetUniformLocation(ph.program, "uIndirectSkyColor"), g.indirectSkyColor.r, g.indirectSkyColor.g, g.indirectSkyColor.b);
		glUniform1i(glGetUniformLocation(ph.program, "uLightingDebugMode"), 0);
		glUniform1i(glGetUniformLocation(ph.program, "uMobileSurface"), GL_FALSE);
		glUniform1i(ph.shadowEnabled, GL_FALSE);
		glUniform1i(ph.shadowMap, 2);
		const rendering::OccluderSet occluders = rendering::BuildOccluders(loadedScene.objetos);
		glUniform1i(glGetUniformLocation(ph.program, "uOccluderCount"), occluders.direct);
		{
			char value[PROP_VALUE_MAX] = {};
			const int cap = __system_property_get("debug.escapetheuab.indirectocc", value) > 0 ? std::clamp(std::atoi(value), 0, 24) : kDefaultIndirectOccluders;
			glUniform1i(glGetUniformLocation(ph.program, "uIndirectOccluderCount"), std::min(occluders.indirect, cap));
		}
		if (ph.zeroBlock) {
			glBindBuffer(GL_UNIFORM_BUFFER, ph.zeroBlock);
			GLint size = 0;
			glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_SIZE, &size);
			glBufferSubData(GL_UNIFORM_BUFFER, 0, std::min<GLsizeiptr>(size, sizeof(occluders.block)), &occluders.block);
			glBindBuffer(GL_UNIFORM_BUFFER, 0);
		}
		__android_log_print(ANDROID_LOG_INFO, kTag, "Shared shader: %d direct and %d indirect occluders uploaded", occluders.direct, occluders.indirect);
		std::vector<rendering::SceneLight> slots(rendering::kMaxLights);
		slots[0] = rendering::FillLight();
		for (std::size_t i = 0; i < impl->sceneLights.size(); ++i) slots[static_cast<std::size_t>(rendering::kFirstSceneLightSlot) + i] = impl->sceneLights[i];
		for (int i = 0; i < rendering::kMaxLights; ++i) {
			const auto& l = slots[static_cast<std::size_t>(i)];
			const auto& loc = ph.lights[i];
			glUniform1i(loc.on, l.on ? GL_TRUE : GL_FALSE);
			glUniform4f(loc.position, l.position.x, l.position.y, l.position.z, l.position.w);
			glUniform4f(loc.diffuse, l.diffuse.r, l.diffuse.g, l.diffuse.b, l.diffuse.a);
			glUniform4f(loc.specular, l.specular.r, l.specular.g, l.specular.b, l.specular.a);
			glUniform3f(loc.attenuation, l.attenuation.x, l.attenuation.y, l.attenuation.z);
			glUniform1i(loc.restricted, l.restricted ? GL_TRUE : GL_FALSE);
			glUniform3f(loc.spotDirection, l.spotDirection.x, l.spotDirection.y, l.spotDirection.z);
			glUniform1f(loc.spotCos, l.spotCosCutoff); glUniform1f(loc.spotInner, l.spotInnerCosCutoff); glUniform1f(loc.spotExp, l.spotExponent);
			glUniform1i(loc.area, l.areaSource ? GL_TRUE : GL_FALSE);
			glUniform3f(loc.axisU, l.areaAxisU.x, l.areaAxisU.y, l.areaAxisU.z);
			glUniform3f(loc.axisV, l.areaAxisV.x, l.areaAxisV.y, l.areaAxisV.z);
			glUniform2f(loc.halfSize, l.areaHalfSize.x, l.areaHalfSize.y);
		}
		glUseProgram(0);
		__android_log_print(ANDROID_LOG_INFO, kTag, "Shared shader: %zu scene lamps + fill light uploaded (indirect %.2f, fog %.3f)", impl->sceneLights.size(), g.indirectIntensity, g.fogDensity);
	}
	// Baked light visibility: shipped grid -> local cache -> background bake; the exact path runs until one is resident.
	if (impl->phong.ready && impl->bakedVariant && impl->bakedGl.Usable()) {
		impl->bakedSlotLamps = impl->sceneLights;   // exactly what was uploaded to slots 4.. (slot -> channel is derived from it)
		rendering::BakedLightingController::Options options;
		const std::filesystem::path assetRoot = scenePath.parent_path().parent_path();
		options.shippedDirectory = assetRoot / rendering::kShippedGridDirectory;
		{
			std::ifstream sceneFile(scenePath, std::ios::binary);
			std::ostringstream sceneBytes; sceneBytes << sceneFile.rdbuf();
			const std::string bytes = sceneBytes.str();
			options.shippedKey = bytes.empty() ? 0 : rendering::ShippedGridKey(rendering::gles::NormalizeNewlines(bytes));
		}
		// Writable cache: <app files>/lightvis-cache, a sibling of quest-content. Never inside the hash-verified bundle
		// directory. Any other layout (tests, side-loaded assets) simply runs without a disk cache.
		const std::filesystem::path bundleParent = assetRoot.parent_path().parent_path();
		if (bundleParent.filename() == "quest-content") options.cacheDirectory = bundleParent.parent_path() / "lightvis-cache";
		options.bakeThreads = 2;
		const unsigned long long shippedKey = options.shippedKey;
		impl->bakedController.Configure(std::move(options));
		// The shader's occluders (zeroBlock) and lamp uniforms are written once, here, so the grid must describe exactly this
		// scene for the whole load; gameplay mutates scene_ later and must never reach the grid. The build itself starts at the
		// first shared-shader draw, so a session that never uses that shader pays neither the CPU nor the 12 MB.
		impl->bakedLoadObjects = loadedScene.objetos;
		__android_log_print(ANDROID_LOG_INFO, kTag, "Baked lighting: shipped key %016llx, disk cache %s",
			shippedKey, bundleParent.filename() == "quest-content" ? "on" : "off");
	} else {
		impl->bakedController.Disable();
	}

	// One 512x512 comparison depth map, irrespective of the selected scene shader.
	std::string shadowError;
	if (!impl->headlampShadow.Initialize(Compile, shadowError))
		__android_log_print(ANDROID_LOG_WARN, kTag, "Quest headlamp disabled: %s", shadowError.c_str());
	else
		__android_log_print(ANDROID_LOG_INFO, kTag, "Quest headlamp: %dx%d shared stereo geometry depth map",
			vr::headlamp::ShadowResolution, vr::headlamp::ShadowResolution);

	gameToXr_ = vr::space::GameToXrAtSpawn(loadedScene.spawn.pies, loadedScene.spawn.direccion);
	impl->gameToXr_ = gameToXr_;
	const float navFloorZ = loadedScene.animados.empty() ? -3.05f : loadedScene.animados.front().position.z;
	impl->mazeNavMap = game::nav::BuildNavMap(loadedScene, navFloorZ);
	const auto safe = std::find_if(loadedScene.objetos.begin(), loadedScene.objetos.end(),
		[](const SceneObject& object) { return object.id == "lab_safe"; });
	const auto labDoor = std::find_if(impl->mazeNavMap.doors.begin(), impl->mazeNavMap.doors.end(),
		[](const game::nav::DoorPoint& door) { return door.id == "Puerta_Lab_1"; });
	if (safe != loadedScene.objetos.end() && labDoor != impl->mazeNavMap.doors.end()) {
		impl->mazeGuidance = game::nav::BuildMazeGuidance(impl->mazeNavMap, labDoor->position,
			glm::vec2(safe->position.x, safe->position.y));
		impl->mazeNavRoute = impl->mazeGuidance.toSafe;
	}
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest blood arrows: in=%s/%zu back=%s/%zu (maze only, scene-deterministic)",
		impl->mazeGuidance.toSafe.valid ? "ready" : "unavailable", impl->mazeGuidance.toSafe.plan.signs.size(),
		impl->mazeGuidance.toExit.valid ? "ready" : "unavailable", impl->mazeGuidance.toExit.plan.signs.size());
	scene_ = std::move(loadedScene);
	scenePath_ = scenePath;
	impl_ = std::move(impl);
	loaded_ = true;
	return true;
}

void QuestSceneRenderer::SetBloodNavigation(bool active, const glm::vec3& playerGamePosition, bool toExit)
{
	if (!impl_) return;
	if (impl_->mazeNavToExit != toExit) {
		impl_->mazeNavToExit = toExit;
		impl_->mazeNavRoute = toExit ? impl_->mazeGuidance.toExit : impl_->mazeGuidance.toSafe;
	}
	impl_->mazeNavigationActive = active;
	impl_->mazeNavigationPosition = playerGamePosition;
}

void QuestSceneRenderer::UpdateMenuStorm(bool titleVisible, double deltaSeconds)
{
	if (!loaded_ || !impl_) return;
	// Advance once per XR frame, not once per eye. Lower peak intensity in VR.
	impl_->stormStrength = rendering::menu_storm::VrStrength * impl_->stormClock.Step(titleVisible, deltaSeconds);
	impl_->stormLights = rendering::menu_storm::Lights(scene_.objetos, impl_->stormStrength);
}

void QuestSceneRenderer::PlaceHirity(const glm::mat4& viewGame, float time, bool scare)
{
	if (!loaded_ || !impl_) return;
	for (const auto& item : impl_->drawItems) {
		const ObjModel* face = item.hirityFaces[rendering::night::kScaryFace];
		if (!face) continue;
		glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
		for (const auto& batch : face->batches)
			for (const auto& vertex : batch.vertices) { lo = glm::min(lo, vertex.position); hi = glm::max(hi, vertex.position); }
		if (lo.x > hi.x) return;
		hirityApparitionMatrix_ = scare ? rendering::night::ScareMatrix(viewGame, lo, hi, time, 1.15f)
			: rendering::night::ApparitionMatrix(viewGame, lo, hi, time);
		hirityApparition_ = true;
		return;
	}
}

void QuestSceneRenderer::SetHirityApparition(const glm::mat4& viewGame, float time) { PlaceHirity(viewGame, time, false); }
void QuestSceneRenderer::SetHirityScare(const glm::mat4& viewGame, float time) { PlaceHirity(viewGame, time, true); }

namespace
{
	// Pending hidden pieces: lamp position (game space) and flat outline pose for this eye.
	template <class Model> struct PieceOutline { const Model* model{}; glm::mat4 matrix{1.0f}; };

	template <class Items, class Objects>
	auto CollectPieces(const Items& items, const Objects& objects, const ::physics::PhysicsScene* physicsScene,
		const std::array<int, 2>& wanted, float strength, const glm::vec3& eye, std::array<glm::vec4, 2>& lamps)
	{
		std::array<PieceOutline<ObjModel>, 2> outlines{};
		if (strength <= 0.0f) return outlines;
		for (const auto& item : items)
			for (std::size_t slot = 0; slot < wanted.size(); ++slot) {
				const int index = wanted[slot];
				if (index < 0 || static_cast<int>(item.objectIndex) != index || !item.model || !item.model->bounds.valid ||
					(physicsScene && !physicsScene->IsObjectEnabled(index))) continue;
				const auto& object = objects[item.objectIndex];
				const glm::mat4 matrix = physicsScene ? physicsScene->VisualMatrixOf(index, object) : ObjectMatrix(object);
				const auto& bounds = item.model->bounds;
				lamps[slot] = glm::vec4(glm::vec3(matrix * glm::vec4((bounds.lo + bounds.hi) * 0.5f, 1.0f)),
					game::help::PiecePulse(strength, rendering::server_activity::Time()));
				outlines[slot] = {item.model, game::help::OutlineMatrix(matrix, bounds.lo, bounds.hi, eye)};
			}
		return outlines;
	}

	struct OutlineState
	{
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE), offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
		OutlineState()
		{
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			glDisable(GL_CULL_FACE);
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(-2.0f, -2.0f);
		}
		~OutlineState()
		{
			glPolygonOffset(0.0f, 0.0f);
			if (!offset) glDisable(GL_POLYGON_OFFSET_FILL);
			if (culling) glEnable(GL_CULL_FACE);
			if (!blend) glDisable(GL_BLEND);
		}
	};
}

void QuestSceneRenderer::SetPieceHelp(float strength, const std::array<int, 2>& objects)
{
	pieceHelp_ = strength;
	pieceHelpObjects_ = objects;
}

void QuestSceneRenderer::SetExitHighlight(float boost) { if (impl_) impl_->exitHighlight = boost; }

void QuestSceneRenderer::Update(float deltaSeconds)
{
	if (impl_ && std::isfinite(deltaSeconds) && deltaSeconds > 0.0f) {
		impl_->accentSeconds += std::min(deltaSeconds,0.1f);
		impl_->boardIntensity = vr::accent::BoardIntensity(impl_->accentSeconds);
	}
	if (loaded_) glb::UpdateAnimatedObjects(animated_, std::max(0.0f, deltaSeconds));
}

glm::vec3 QuestSceneRenderer::GamePositionToXr(const glm::vec3& position) const
{
	return glm::vec3(gameToXr_ * glm::vec4(position, 1.0f));
}

glm::vec3 QuestSceneRenderer::GameDirectionToXr(const glm::vec3& direction) const
{
	return glm::mat3(gameToXr_) * direction;
}

glm::vec3 QuestSceneRenderer::XrDirectionToGame(const glm::vec3& direction) const
{
	return glm::transpose(glm::mat3(gameToXr_)) * direction;
}

glm::vec3 QuestSceneRenderer::XrPositionToGame(const glm::vec3& position) const
{
	return glm::transpose(glm::mat3(gameToXr_)) * (position - glm::vec3(gameToXr_[3]));
}

bool QuestSceneRenderer::SharedShaderAvailable() const { return impl_ && impl_->phong.ready; }

void QuestSceneRenderer::PrepareHeadlamp(const vr::space::RigPose& head, bool active, const ::physics::PhysicsScene* physicsScene)
{
	shadowCounters_.Reset();
	if (!loaded_ || !impl_) return;
	auto& renderer = *impl_;
	const glm::mat4 xrToGame = glm::inverse(gameToXr_);
	renderer.headlamp = vr::headlamp::Build(head, xrToGame, active && physicsScene && renderer.headlampShadow.Ready());
	if (!renderer.headlamp.on) return;
	const glm::mat4 vp = vr::headlamp::ShadowProjection(glm::vec3(renderer.headlamp.position), renderer.headlamp.spotDirection);
	renderer.headlampVP = vp;
	renderer.headlampXrVP = vp * xrToGame;
	renderer.headlampShadow.Render([&](GLint mvp) {
		for (const auto& item : renderer.drawItems) {
			if (!physicsScene->IsObjectEnabled(static_cast<int>(item.objectIndex))) continue;
			const SceneObject& object = scene_.objetos[item.objectIndex];
			if (!object.visible) continue;
			glm::mat4 model = physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object);
			const ObjModel* drawModel = item.model;
			// Match visible Hirity geometry, including the current face/gaze.
			if (const ObjModel* face = item.hirityFaces[static_cast<std::size_t>(std::clamp(hirityFace_, 0, 12))]) {
				drawModel = face;
				model = rendering::BlendHirityGaze(model, hirityGaze_, hirityGazeWeight_);
			}
			const std::size_t instances = item.sectionMatrices.empty() ? 1 : item.sectionMatrices.size();
			for (std::size_t instance = 0; instance < instances; ++instance) {
				const glm::mat4& world = item.sectionMatrices.empty() ? model : item.sectionMatrices[instance];
				if (drawModel->bounds.Outside(vp, world)) continue;
				const glm::mat4 lightMvp = vp * world;
				glUniformMatrix4fv(mvp, 1, GL_FALSE, glm::value_ptr(lightMvp));
				for (const Batch& batch : drawModel->batches) {
					if (batch.materialName == "escape_window_glass" || !batch.vertexCount) continue;
					glBindVertexArray(batch.vao);
					glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
					++shadowCounters_.drawCalls;
					shadowCounters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
				}
			}
		}
		for (const glb::AnimatedObject& object : animated_.objetos) {
			const glm::mat4 base = glb::ObjectBaseMatrix(object) * glb::YUpToZUpMatrix();
			for (std::size_t node = 0; node < object.modelo->nodos.size(); ++node) {
				const int mesh = object.modelo->nodos[node].meshIndex;
				if (mesh < 0) continue;
				const glm::mat4 model = base * glb::NodeWorldMatrix(*object.modelo, object.pose, static_cast<int>(node));
				for (const glb::GlbPrimitive& primitive : object.modelo->mallas[mesh].primitivas) {
					const auto gpuIt = renderer.glbPrimitives.find(&primitive);
					if (gpuIt == renderer.glbPrimitives.end()) continue;
					const auto& gpu = gpuIt->second;
					if (gpu.bounds.Outside(vp, model) || !gpu.indexCount) continue;
					const glm::mat4 lightMvp = vp * model;
					glUniformMatrix4fv(mvp, 1, GL_FALSE, glm::value_ptr(lightMvp));
					glBindVertexArray(gpu.vao);
					glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
					++shadowCounters_.drawCalls;
					shadowCounters_.triangles += static_cast<uint32_t>(gpu.indexCount / 3);
				}
			}
		}
	});
}

void QuestSceneRenderer::Draw(const glm::mat4& viewProjection, const ::physics::PhysicsScene* physicsScene,
	const glm::mat4* projection, const glm::mat4* view)
{
	if (!loaded_ || !impl_) return;
	counters_.Reset();
	if (sharedShader_ && impl_->phong.ready && projection && view) {
		DrawShared(*projection, *view, physicsScene);
		DrawVictoryFx(*projection, *view);
		return;
	}
	glUseProgram(impl_->program);
	impl_->BindAccent(impl_->accent);
	const auto& lighting = impl_->lighting;
	const glm::vec3 eye = view ? glm::vec3(glm::inverse(*view)[3]) : glm::vec3(0.0f);
	glUniform3fv(impl_->cameraPosition, 1, glm::value_ptr(eye));
	glUniform1f(impl_->fogDensity, view ? lighting.fogDensity : 0.0f);
	glUniform1f(impl_->directScale, lighting.directLightScale);
	glUniform1f(impl_->ambientBase, lighting.indirectAmbientBase);
	glUniform1f(impl_->exposure, atmosphereExposure_);
	glUniform1f(impl_->indirectIntensity, lighting.indirectIntensity);
	glUniform3fv(impl_->indirectFloorColor, 1, glm::value_ptr(lighting.indirectFloorColor));
	glUniform3fv(impl_->indirectSkyColor, 1, glm::value_ptr(lighting.indirectSkyColor));
	glUniform3f(impl_->materialEmission, 0.0f, 0.0f, 0.0f);
	const auto& headlamp = impl_->headlamp;
	constexpr std::size_t head = vr::headlamp::NativeSlot;
	const bool headlampOn = headlamp.on;
	const glm::vec3 headPosition(gameToXr_ * headlamp.position);
	const glm::vec3 headDirection = glm::mat3(gameToXr_) * headlamp.spotDirection;
	glUniform4f(impl_->lightPositions[head], headPosition.x, headPosition.y, headPosition.z, headlampOn ? 1.0f : 0.0f);
	if (headlampOn) {
		glUniform4fv(impl_->lightColors[head], 1, glm::value_ptr(headlamp.diffuse));
		glUniform4f(impl_->lightSpots[head], headDirection.x, headDirection.y, headDirection.z, headlamp.spotCosCutoff);
		glUniform4f(impl_->lightAttenuations[head], headlamp.attenuation.x, headlamp.attenuation.y, headlamp.attenuation.z, headlamp.spotInnerCosCutoff);
	}
	impl_->headlampShadow.Bind(impl_->shadowMap, impl_->shadowVP, impl_->headlampXrVP);
	const std::size_t lampCount = std::min(impl_->lights.size(), static_cast<std::size_t>(kMaxLights - 1));
	glUniform1i(impl_->lightCount, static_cast<GLint>(lampCount + 1));
	for (std::size_t i = 0; i < lampCount; ++i) {
		const std::size_t slot = i + 1;
		const glm::vec3 worldPosition = glm::vec3(gameToXr_ * glm::vec4(impl_->lights[i].position, 1.0f));
		const GLint positionLocation = impl_->lightPositions[slot], colorLocation = impl_->lightColors[slot];
		if (positionLocation >= 0) glUniform4f(positionLocation, worldPosition.x, worldPosition.y, worldPosition.z, 1.0f);
		const std::string& lampId = i < impl_->sceneLights.size() ? impl_->sceneLights[i].id : impl_->corridorSpill.id;
		const float serverLevel = rendering::server_activity::FixtureScale(lampId, rendering::server_activity::Time());
		const glm::vec3 fixtureRatio = lampId == rendering::server_activity::FixtureId
			? Impl::FixtureLightRatio(glm::vec3(impl_->lights[i].color)) : glm::vec3(1.0f);
		if (colorLocation >= 0) glUniform4f(colorLocation, impl_->lights[i].color.r * serverLevel * fixtureRatio.r, impl_->lights[i].color.g * serverLevel * fixtureRatio.g, impl_->lights[i].color.b * serverLevel * fixtureRatio.b, 1.0f);
		const auto& light = impl_->lights[i];
		const glm::vec3 direction = glm::normalize(glm::mat3(gameToXr_) * light.direction);
		glUniform4f(impl_->lightSpots[slot], direction.x, direction.y, direction.z, light.outerCos);
		glUniform4f(impl_->lightAttenuations[slot], light.attenuation.x, light.attenuation.y, light.attenuation.z, light.innerCos);
	}
	glUniformMatrix4fv(impl_->viewProjection, 1, GL_FALSE, glm::value_ptr(viewProjection));
	{ const glm::mat4 xrToGame = glm::inverse(gameToXr_); glUniformMatrix4fv(impl_->xrToGame, 1, GL_FALSE, glm::value_ptr(xrToGame)); }
	impl_->BeginInfection(impl_->infection);
	glActiveTexture(GL_TEXTURE0);
	glUniform1i(impl_->texture, 0);
	glUniform1i(impl_->normalTexture, 1);
	GLuint boundTexture = ~0u;
	std::vector<WindowGlassDraw> windowGlass;
	const bool cameraCull = QuestCameraCullEnabled();
	const glm::mat4 cameraCullVP = viewProjection;
	unsigned cameraCandidates = 0, cameraRejected = 0;
	std::array<glm::vec4, 2> lamps{};
	const auto outlines = CollectPieces(impl_->drawItems, scene_.objetos, physicsScene, pieceHelpObjects_, pieceHelp_,
		glm::vec3(glm::inverse(gameToXr_) * glm::vec4(eye, 1.0f)), lamps);
	glUniform4f(impl_->hintFlat, 0.0f, 0.0f, 0.0f, 0.0f);
	impl_->stainDecals.clear();
	glUniform4fv(impl_->hintLamp, 2, &lamps[0].x);
	for (const auto& item : impl_->drawItems) {
		if (physicsScene && !physicsScene->IsObjectEnabled(static_cast<int>(item.objectIndex))) continue;
		const SceneObject& object = scene_.objetos[item.objectIndex];
		if (!object.visible) continue;
		if (rendering::IsBloodDecalObject(object.id)) {
			const glm::mat4 decalModel = gameToXr_ * (physicsScene
				? physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object) : ObjectMatrix(object));
			const GLuint decalTexture = item.hasOverride ? item.overrideTexture
				: (!item.model->batches.empty() ? item.model->batches.front().textureName : 0);
			impl_->stainDecals.push_back({decalModel, decalTexture,
				object.material.runtimeTintEnabled ? object.material.runtimeTint.x : 1.0f, rendering::IsInkMaskDecal(object.id)});
			continue;
		}
		glm::vec3 runtimeTint = object.material.runtimeTintEnabled
			? object.material.runtimeTint : glm::vec3(1.0f);
		if (object.id == "hiriti") {
			const auto corruption = rendering::infection::HirityTint(
				rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
			runtimeTint *= glm::vec3(corruption[0], corruption[1], corruption[2]);
			runtimeTint *= rendering::hirity_overload::Tint(rendering::hirity_overload::Level(),
				std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
			runtimeTint *= rendering::victory_fx::HirityEnergyTint(rendering::final_sequence::Current());   // V7.6
		}
		glm::mat4 gameModel = physicsScene
			? physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object)
			: ObjectMatrix(object);
		if (object.id == "hiriti") rendering::final_sequence::SetHirityWorld(gameModel);   // espacio de juego
		const ObjModel* drawModel = item.model;
		const bool apparition = hirityApparition_ && object.id == "hiriti";
		if (const ObjModel* face = item.hirityFaces[static_cast<std::size_t>(std::clamp(hirityFace_, 0, 12))]) {
			drawModel = face;
			gameModel = apparition ? hirityApparitionMatrix_
				: rendering::BlendHirityGaze(gameModel, hirityGaze_, hirityGazeWeight_);
		}
		if (object.id == "hiriti" && !apparition) {   // V7.6: sacudida, susto y colapso; arcos siguen la matriz dibujada
			gameModel = gameModel * rendering::victory_fx::HirityPose(rendering::final_sequence::Current());
			rendering::final_sequence::SetHirityWorld(gameModel);
		}
		// In front of walls and furniture, keeping its own depth order.
		if (apparition) glDepthRangef(0.0f, 0.02f);
		++counters_.objectsDrawn;
		if (item.accent.Valid()) impl_->BindAccent(impl_->accent,&item.accent);
		const glm::vec2 tile = item.hasOverride ? object.material.tileSize : glm::vec2(1.0f);
		glUniform1i(impl_->worldTiling, item.hasOverride ? GL_TRUE : GL_FALSE);
		impl_->SetInfectionObject(impl_->infection, object.id);
		glUniform2f(impl_->tileSize, tile.x, tile.y);
		glUniform1i(impl_->hasNormalMap, item.overrideNormalTexture ? GL_TRUE : GL_FALSE);
		glUniform1f(impl_->normalMapStrength, (object.material.presente ? object.material.normalStrength : 1.0f) * MazeNormalStrengthScale(object.id));
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, item.overrideNormalTexture);
		glActiveTexture(GL_TEXTURE0);
		const std::size_t instances = item.sectionMatrices.empty() ? 1 : item.sectionMatrices.size();
		for (std::size_t instance = 0; instance < instances; ++instance) {
			const glm::mat4 worldModel = gameToXr_ * (item.sectionMatrices.empty() ? gameModel : item.sectionMatrices[instance]);
			++cameraCandidates;
			if (cameraCull && drawModel->bounds.Outside(cameraCullVP, worldModel)) {
				++cameraRejected;
				continue;
			}
			glUniformMatrix4fv(impl_->model, 1, GL_FALSE, glm::value_ptr(worldModel));
			for (const Batch& batch : drawModel->batches) {
				if (batch.materialName == "escape_window_glass") {
					if (batch.textureName) windowGlass.push_back({&batch, worldModel});
					continue;
				}
				const GLuint textureName = item.hasOverride ? item.overrideTexture : batch.textureName;
				glUniform1i(impl_->hasTexture, textureName ? GL_TRUE : GL_FALSE);
				glUniform2f(impl_->clueLight, apparition ? 0.6f : textureName && !item.hasOverride ? batch.clueLight : 0.0f,
					apparition ? 0.9f : textureName && !item.hasOverride ? batch.clueCeiling : 0.0f);
				// The UAB sign glows with its own paint: a flickering, texture-proportional floor.
				if (object.id == rendering::sign::kObjectId && batch.materialName == rendering::sign::kLitMaterial)
					glUniform2f(impl_->clueLight, rendering::server_activity::FixtureScale(object.id,
						rendering::server_activity::Time()), 1.0f);
				const glm::vec3 diffuse = batch.diffuse * runtimeTint;
				glUniform4f(impl_->color, diffuse.r, diffuse.g, diffuse.b, 1.0f);
				const auto ledLevels = rendering::server_activity::RackLevels(object.id, rendering::server_activity::Time());
				glm::vec3 emission = batch.emission * rendering::LampEmissionScale(object, true) *
					rendering::server_activity::FixtureScale(object.id, rendering::server_activity::Time()) *
					rendering::server_activity::MaterialScale(batch.materialName, ledLevels);
				if (object.id == rendering::server_activity::FixtureId) {
					const auto tint = rendering::infection::FixtureEmissionTint(rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
					emission *= glm::vec3(tint[0], tint[1], tint[2]);
				}
				glUniform3fv(impl_->materialEmission, 1, glm::value_ptr(emission));
				if (textureName != boundTexture) {
					glBindTexture(GL_TEXTURE_2D, textureName);
					boundTexture = textureName;
					++counters_.textureBinds;
				}
				glBindVertexArray(batch.vao);
				glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
				++counters_.drawCalls; counters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
			}
		}
		if (item.accent.Valid()) impl_->BindAccent(impl_->accent);
		if (apparition) glDepthRangef(0.0f, 1.0f);
	}
	glUniform3f(impl_->materialEmission, 0.0f, 0.0f, 0.0f);
	if (outlines[0].model || outlines[1].model) {
		const OutlineState state;
		glUniform4f(impl_->hintFlat, 1.0f, 0.70f, 0.24f, 0.92f * pieceHelp_);
		glUniformMatrix4fv(impl_->viewProjection, 1, GL_FALSE, glm::value_ptr(viewProjection));
		for (const auto& outline : outlines) {
			if (!outline.model) continue;
			glUniformMatrix4fv(impl_->model, 1, GL_FALSE, glm::value_ptr(gameToXr_ * outline.matrix));
			for (const Batch& batch : outline.model->batches) {
				glBindVertexArray(batch.vao);
				glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
				++counters_.drawCalls;
			}
		}
		glUniform4f(impl_->hintFlat, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	impl_->EndInfection(impl_->infection);
	glUniform2f(impl_->clueLight, 0.0f, 0.0f); // no floor for animated objects or glass
	glUniformMatrix4fv(impl_->viewProjection, 1, GL_FALSE, glm::value_ptr(viewProjection));
	for (const glb::AnimatedObject& object : animated_.objetos) {
		const auto accent = impl_->doorAccents.find(object.id);
		impl_->BindAccent(impl_->accent,accent != impl_->doorAccents.end() ? &accent->second : nullptr, impl_->Highlight(object.id));
		const glm::mat4 base = gameToXr_ * glb::ObjectBaseMatrix(object) * glb::YUpToZUpMatrix();
		for (std::size_t node = 0; node < object.modelo->nodos.size(); ++node) {
			const int mesh = object.modelo->nodos[node].meshIndex;
			if (mesh < 0) continue;
			const glm::mat4 model = base * glb::NodeWorldMatrix(*object.modelo, object.pose, static_cast<int>(node));
			glUniformMatrix4fv(impl_->model, 1, GL_FALSE, glm::value_ptr(model));
			glUniformMatrix4fv(impl_->viewProjection, 1, GL_FALSE, glm::value_ptr(viewProjection));
			for (const glb::GlbPrimitive& primitive : object.modelo->mallas[mesh].primitivas) {
				const auto gpuIt = impl_->glbPrimitives.find(&primitive);
				if (gpuIt == impl_->glbPrimitives.end()) continue;
				const GpuGlbPrimitive& gpu = gpuIt->second;
				glUniform1i(impl_->hasTexture, gpu.texture ? GL_TRUE : GL_FALSE); glUniform1i(impl_->worldTiling, GL_FALSE); glUniform1i(impl_->hasNormalMap, GL_FALSE);
				const auto& c = gpu.color;
				glUniform4f(impl_->color, c.r, c.g, c.b, c.a);
				glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gpu.texture);
				glUniform1i(impl_->texture, 0);
				glBindVertexArray(gpu.vao);
				glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
				++counters_.drawCalls; ++counters_.textureBinds; counters_.triangles += static_cast<uint32_t>(gpu.indexCount / 3);
			}
		}
	}
	impl_->DrawRoots(viewProjection * gameToXr_, XrPositionToGame(eye), view ? lighting.fogDensity : 0.0f, counters_);
	impl_->BindAccent(impl_->accent);
	impl_->DrawFixtures(viewProjection * gameToXr_, XrPositionToGame(eye),
		view ? lighting.fogDensity : 0.0f,counters_);
	glUseProgram(impl_->program);
	if (!windowGlass.empty()) {
		if (view) std::sort(windowGlass.begin(), windowGlass.end(), [&](const auto& a, const auto& b) {
			return ((*view) * a.matrix)[3].z < ((*view) * b.matrix)[3].z;
		});
		rendering::WindowGlassPass glassPass;
		glUniform1i(impl_->worldTiling, GL_FALSE);
		glUniform1i(impl_->hasNormalMap, GL_FALSE);
		glUniform1i(impl_->hasTexture, GL_TRUE);
		glActiveTexture(GL_TEXTURE0);
		// Native emergency shader has no portal occlusion: light the panes
		// themselves, rather than incorrectly illuminating through solid walls.
		const float glow = rendering::menu_storm::GlassGlow(impl_->stormStrength);
		for (const auto& glass : windowGlass) {
			const Batch& batch = *glass.batch;
			glUniform3f(impl_->materialEmission, glow, glow, glow);
			glUniformMatrix4fv(impl_->model, 1, GL_FALSE, glm::value_ptr(glass.matrix));
			glUniform4f(impl_->color, batch.diffuse.r, batch.diffuse.g, batch.diffuse.b, 1.0f);
			glBindTexture(GL_TEXTURE_2D, batch.textureName);
			glBindVertexArray(batch.vao);
			glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
			++counters_.drawCalls; ++counters_.textureBinds; counters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
		}
		glUniform3f(impl_->materialEmission, 0.0f, 0.0f, 0.0f);
	}
	impl_->DrawStainDecals(viewProjection, gameToXr_, impl_->headlamp, impl_->headlamp.attenuation,
		impl_->lighting.indirectAmbientBase * impl_->lighting.indirectIntensity, counters_);
	impl_->DrawMazeDecals(viewProjection, gameToXr_, impl_->headlamp, impl_->headlamp.attenuation,
		impl_->lighting.indirectAmbientBase * impl_->lighting.indirectIntensity, counters_);
	LogCameraCullSample("native", cameraCandidates, cameraRejected);
	glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
	if (projection && view) DrawVictoryFx(*projection, *view);
}

// V7.6: efectos de la victoria. Se calculan del mismo Presentation en ambos ojos (determinista), asi que son
// estereoscopicamente coherentes; no mueven la camara ni anaden luces.
void QuestSceneRenderer::DrawVictoryFx(const glm::mat4& projection, const glm::mat4& view)
{
	if (!loaded_ || !impl_) return;
	const glm::mat4 viewGame = view * gameToXr_;
	counters_.drawCalls += static_cast<uint32_t>(impl_->victoryFx.Draw(rendering::final_sequence::Current(),
		projection * viewGame, viewGame, true, true));
}

void QuestSceneRenderer::PrepareDust(const glm::vec3& headXr, float seconds, int budget)
{
	if (!loaded_ || !impl_) return;
	impl_->dustCount = 0;
	if (!impl_->dustProgram || !impl_->dustVao || !impl_->dustVbo || budget <= 0) return;
	const auto batch = vr::atmosphere::BuildDust(impl_->dustEmitters, impl_->dustEmitterCount,
		XrPositionToGame(headXr), budget, seconds);
	if (!batch.count) return;
	GLint oldBuffer = 0;
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
	glBindBuffer(GL_ARRAY_BUFFER, impl_->dustVbo);
	glBufferSubData(GL_ARRAY_BUFFER, 0, batch.count * sizeof(rendering::DustParticle), batch.particles.data());
	glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldBuffer));
	impl_->dustCount = batch.count;
}

void QuestSceneRenderer::DrawDust(const glm::mat4& viewProjection)
{
	if (!loaded_ || !impl_ || impl_->dustCount == 0) return;
	GLint oldProgram = 0, oldVao = 0;
	glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
	{
		rendering::WindowGlassPass transparentPass;
		glUseProgram(impl_->dustProgram);
		const glm::mat4 gameViewProjection = viewProjection * gameToXr_;
		glUniformMatrix4fv(impl_->dustViewProjection, 1, GL_FALSE, glm::value_ptr(gameViewProjection));
		glBindVertexArray(impl_->dustVao);
		glDrawArrays(GL_POINTS, 0, impl_->dustCount);
		++counters_.drawCalls;
	}
	glBindVertexArray(static_cast<GLuint>(oldVao));
	glUseProgram(static_cast<GLuint>(oldProgram));
}

uint64_t QuestSceneRenderer::TextureBytes() const { return impl_ ? impl_->textureBytes : 0; }

void QuestSceneRenderer::DrawShared(const glm::mat4& projection, const glm::mat4& view, const ::physics::PhysicsScene* physicsScene)
{
	auto& ph = impl_->phong;
	// The shader sees GAME space (Z up): lights, tiling, occluders and fog are the desktop maths unchanged.
	const glm::mat4 viewGame = view * gameToXr_;
	glUseProgram(ph.program);
	if (impl_->bakedVariant) {
		if (!impl_->bakedStarted) {
			impl_->bakedStarted = true;
			impl_->bakedController.Update(impl_->bakedLoadObjects);   // starts the worker thread; never blocks
			impl_->bakedLoadObjects = {};
		}
		impl_->bakedGl.Step(impl_->bakedController, impl_->bakedSlotLamps);   // at most one 3D texture upload per call
		impl_->bakedGl.Bind();
	}
	impl_->BindAccent(ph.accent);
	// The same existing slots and occlusion shader as desktop.
	const auto uploadLight = [&](int slot, const rendering::SceneLight& light, bool enabled) {
		const auto& loc = ph.lights[slot];
		glUniform1i(loc.on, enabled ? GL_TRUE : GL_FALSE);
		if (!enabled) return;
		glUniform4fv(loc.position, 1, glm::value_ptr(light.position));
		glUniform4fv(loc.diffuse, 1, glm::value_ptr(light.diffuse));
		glUniform4fv(loc.specular, 1, glm::value_ptr(light.specular));
		glUniform3fv(loc.attenuation, 1, glm::value_ptr(light.attenuation));
		glUniform1i(loc.restricted, GL_TRUE);
		glUniform3fv(loc.spotDirection, 1, glm::value_ptr(light.spotDirection));
		glUniform1f(loc.spotCos, light.spotCosCutoff);
		glUniform1f(loc.spotInner, light.spotInnerCosCutoff);
		glUniform1f(loc.spotExp, light.spotExponent);
		glUniform1i(loc.area, GL_FALSE);
		glUniform2f(loc.halfSize, 0.0f, 0.0f);
	};
	for (std::size_t i = 0; i < impl_->stormLights.size(); ++i) {
		const auto& light = impl_->stormLights[i];
		uploadLight(rendering::menu_storm::FirstSlot + static_cast<int>(i), light, light.on);
	}
	if (impl_->hasCorridorSpill && !impl_->stormLights[rendering::kCorridorSpillSlot - rendering::menu_storm::FirstSlot].on)
		uploadLight(rendering::kCorridorSpillSlot, impl_->corridorSpill, true);
	// Only update radiometry: area geometry and the baked slot/channel mapping stay intact.
	for (std::size_t i = 0; i < impl_->sceneLights.size(); ++i) {
		const auto& light = impl_->sceneLights[i];
		if (light.id != rendering::server_activity::FixtureId) continue;
		const auto& loc = ph.lights[rendering::kFirstSceneLightSlot + i];
		const float level = rendering::server_activity::FixtureScale(light.id, rendering::server_activity::Time());
		const glm::vec3 ratio = Impl::FixtureLightRatio(glm::vec3(light.diffuse));
		glUniform4f(loc.diffuse, light.diffuse.r * level * ratio.r, light.diffuse.g * level * ratio.g, light.diffuse.b * level * ratio.b, light.diffuse.a);
		glUniform4f(loc.specular, light.specular.r * level * ratio.r, light.specular.g * level * ratio.g, light.specular.b * level * ratio.b, light.specular.a);
	}
	uploadLight(vr::headlamp::SharedSlot, impl_->headlamp, impl_->headlamp.on);
	glUniform1i(ph.shadowEnabled, impl_->headlamp.on ? GL_TRUE : GL_FALSE);
	impl_->headlampShadow.Bind(ph.shadowMap, ph.shadowVP, impl_->headlampVP);
	if (ph.zeroBlock) {
		const auto doors = rendering::BuildAnimatedOccluders(scene_.animados, animated_);
		glBindBufferBase(GL_UNIFORM_BUFFER, 0, ph.zeroBlock);
		glBindBuffer(GL_UNIFORM_BUFFER, ph.zeroBlock);
		GLint blockSize = 0;
		glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_SIZE, &blockSize);
		constexpr auto offset = offsetof(rendering::OccluderBlock, animated);
		if (blockSize >= static_cast<GLint>(offset + sizeof(doors)))
			glBufferSubData(GL_UNIFORM_BUFFER, offset, sizeof(doors), doors.data());
		glBindBuffer(GL_UNIFORM_BUFFER, 0);
	}
	glUniformMatrix4fv(ph.projection, 1, GL_FALSE, glm::value_ptr(projection));
	glUniformMatrix4fv(ph.view, 1, GL_FALSE, glm::value_ptr(viewGame));
	const glm::mat4 inverseViewGame = glm::inverse(viewGame);
	glUniformMatrix4fv(ph.inverseView, 1, GL_FALSE, glm::value_ptr(inverseViewGame));
	impl_->BeginInfection(ph.infection);
	glActiveTexture(GL_TEXTURE0);
	glUniform1i(ph.normalMap, 1);
	GLuint boundTexture = ~0u;
	std::vector<WindowGlassDraw> windowGlass;
	const bool cameraCull = QuestCameraCullEnabled();
	const glm::mat4 cameraCullVP = projection * viewGame;
	unsigned cameraCandidates = 0, cameraRejected = 0;
	glVertexAttrib4f(3, 1.0f, 1.0f, 1.0f, 1.0f);   // in_Color (constant; sw_material uses the MTL colours)
	glUniform1i(ph.materialEmissionFlag, GL_TRUE);
	std::array<glm::vec4, 2> lamps{};
	const auto outlines = CollectPieces(impl_->drawItems, scene_.objetos, physicsScene, pieceHelpObjects_, pieceHelp_,
		glm::vec3(inverseViewGame[3]), lamps);
	glUniform4f(ph.hintFlat, 0.0f, 0.0f, 0.0f, 0.0f);
	impl_->stainDecals.clear();
	glUniform4fv(ph.hintLamp, 2, &lamps[0].x);
	for (const auto& item : impl_->drawItems) {
		if (physicsScene && !physicsScene->IsObjectEnabled(static_cast<int>(item.objectIndex))) continue;
		const SceneObject& object = scene_.objetos[item.objectIndex];
		if (!object.visible) continue;
		if (rendering::IsBloodDecalObject(object.id)) {
			const glm::mat4 decalModel = gameToXr_ * (physicsScene
				? physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object) : ObjectMatrix(object));
			const GLuint decalTexture = item.hasOverride ? item.overrideTexture
				: (!item.model->batches.empty() ? item.model->batches.front().textureName : 0);
			impl_->stainDecals.push_back({decalModel, decalTexture,
				object.material.runtimeTintEnabled ? object.material.runtimeTint.x : 1.0f, rendering::IsInkMaskDecal(object.id)});
			continue;
		}
		glm::vec3 runtimeTint = object.material.runtimeTintEnabled
			? object.material.runtimeTint : glm::vec3(1.0f);
		if (object.id == "hiriti") {
			const auto corruption = rendering::infection::HirityTint(
				rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
			runtimeTint *= glm::vec3(corruption[0], corruption[1], corruption[2]);
			runtimeTint *= rendering::hirity_overload::Tint(rendering::hirity_overload::Level(),
				std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
			runtimeTint *= rendering::victory_fx::HirityEnergyTint(rendering::final_sequence::Current());   // V7.6
		}
		glm::mat4 gameModel = physicsScene ? physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object) : ObjectMatrix(object);
		if (object.id == "hiriti") rendering::final_sequence::SetHirityWorld(gameModel);   // espacio de juego
		const ObjModel* drawModel = item.model;
		const bool apparition = hirityApparition_ && object.id == "hiriti";
		if (const ObjModel* face = item.hirityFaces[static_cast<std::size_t>(std::clamp(hirityFace_, 0, 12))]) {
			drawModel = face;
			gameModel = apparition ? hirityApparitionMatrix_
				: rendering::BlendHirityGaze(gameModel, hirityGaze_, hirityGazeWeight_);
		}
		if (object.id == "hiriti" && !apparition) {   // V7.6: sacudida, susto y colapso; arcos siguen la matriz dibujada
			gameModel = gameModel * rendering::victory_fx::HirityPose(rendering::final_sequence::Current());
			rendering::final_sequence::SetHirityWorld(gameModel);
		}
		if (apparition) glDepthRangef(0.0f, 0.02f);
		++counters_.objectsDrawn;
		if (item.accent.Valid()) impl_->BindAccent(ph.accent,&item.accent);
		glUniform1i(ph.worldTiling, object.material.presente ? GL_TRUE : GL_FALSE);
		impl_->SetInfectionObject(ph.infection, object.id);
		glUniform1i(ph.hasNormalMap, item.overrideNormalTexture ? GL_TRUE : GL_FALSE);
		glUniform1f(ph.normalMapStrength, (object.material.presente ? object.material.normalStrength : 1.0f) * MazeNormalStrengthScale(object.id));
		glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, item.overrideNormalTexture); glActiveTexture(GL_TEXTURE0);
		glUniform2f(ph.worldTileSize, object.material.tileSize.x, object.material.tileSize.y);
		glUniform1f(ph.dirtStrength, object.material.dirtStrength);
		glUniform1f(ph.dirtScale, object.material.dirtScale);
		glUniform1f(ph.dirtSeed, object.material.dirtSeed);
		glUniform1f(ph.lampScale, rendering::LampEmissionScale(object, true) *
			rendering::server_activity::FixtureScale(object.id, rendering::server_activity::Time()));
		const auto ledLevels = rendering::server_activity::RackLevels(object.id, rendering::server_activity::Time());
		const std::size_t instances = item.sectionMatrices.empty() ? 1 : item.sectionMatrices.size();
		for (std::size_t instance = 0; instance < instances; ++instance) {
			const glm::mat4& model = item.sectionMatrices.empty() ? gameModel : item.sectionMatrices[instance];
			++cameraCandidates;
			if (cameraCull && drawModel->bounds.Outside(cameraCullVP, model)) {
				++cameraRejected;
				continue;
			}
			glUniformMatrix4fv(ph.model, 1, GL_FALSE, glm::value_ptr(model));
			for (const Batch& batch : drawModel->batches) {
				if (batch.materialName == "escape_window_glass") {
					if (batch.textureName) windowGlass.push_back({&batch, model});
					continue;
				}
				const GLuint textureName = item.hasOverride ? item.overrideTexture : batch.textureName;
				glUniform1i(ph.textur, textureName ? GL_TRUE : GL_FALSE);
				glUniform2f(ph.clueLight, apparition ? 0.6f : textureName && !item.hasOverride ? batch.clueLight : 0.0f,
					apparition ? 0.9f : textureName && !item.hasOverride ? batch.clueCeiling : 0.0f);
				const glm::vec3 emission = item.accent.Valid() ? glm::vec3(0.0f) :
					batch.emission * rendering::server_activity::MaterialScale(batch.materialName, ledLevels);
				glUniform4f(ph.matEmission, emission.r, emission.g, emission.b, 1.0f);
				const glm::vec3 ambient = batch.ambient * runtimeTint;
				const glm::vec3 diffuse = batch.diffuse * runtimeTint;
				glUniform4f(ph.matAmbient, ambient.r, ambient.g, ambient.b, 1.0f);
				glUniform4f(ph.matDiffuse, diffuse.r, diffuse.g, diffuse.b, 1.0f);
				glUniform4f(ph.matSpecular, batch.specular.r, batch.specular.g, batch.specular.b, 1.0f);
				glUniform1f(ph.matShininess, object.material.presente ? rendering::ShininessFromRoughness(object.material.roughness) : batch.shininess);
				if (textureName != boundTexture) { glBindTexture(GL_TEXTURE_2D, textureName); boundTexture = textureName; ++counters_.textureBinds; }
				glBindVertexArray(batch.vao);
				glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
				++counters_.drawCalls; counters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
			}
		}
		if (item.accent.Valid()) impl_->BindAccent(ph.accent);
		if (apparition) glDepthRangef(0.0f, 1.0f);
	}
	// Animated GLB doors retain their texture and receive only their own local wash.
	if (outlines[0].model || outlines[1].model) {
		const OutlineState state;
		glUniform4f(ph.hintFlat, 1.0f, 0.70f, 0.24f, 0.92f * pieceHelp_);
		for (const auto& outline : outlines) {
			if (!outline.model) continue;
			glUniformMatrix4fv(ph.model, 1, GL_FALSE, glm::value_ptr(outline.matrix));
			for (const Batch& batch : outline.model->batches) {
				glBindVertexArray(batch.vao);
				glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
				++counters_.drawCalls;
			}
		}
		glUniform4f(ph.hintFlat, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	impl_->EndInfection(ph.infection);
	glUniform2f(ph.clueLight, 0.0f, 0.0f); // no floor for animated objects or glass
	glUniform1i(ph.materialEmissionFlag, GL_FALSE);
	glUniform1i(ph.worldTiling, GL_FALSE);
	glUniform1f(ph.dirtStrength, 0.0f);
	glUniform1f(ph.lampScale, 1.0f);
	glUniform1i(ph.textur, GL_FALSE);
	glUniform1i(ph.hasNormalMap, GL_FALSE);
	glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0);
	glUniform4f(ph.matEmission, 0.0f, 0.0f, 0.0f, 1.0f);
	glUniform4f(ph.matSpecular, 0.1f, 0.1f, 0.1f, 1.0f);
	glUniform1f(ph.matShininess, 20.0f);
	for (const glb::AnimatedObject& object : animated_.objetos) {
		const auto accent = impl_->doorAccents.find(object.id);
		impl_->BindAccent(ph.accent,accent != impl_->doorAccents.end() ? &accent->second : nullptr, impl_->Highlight(object.id));
		const glm::mat4 base = glb::ObjectBaseMatrix(object) * glb::YUpToZUpMatrix();
		for (std::size_t node = 0; node < object.modelo->nodos.size(); ++node) {
			const int mesh = object.modelo->nodos[node].meshIndex;
			if (mesh < 0) continue;
			glUniformMatrix4fv(ph.model, 1, GL_FALSE, glm::value_ptr(base * glb::NodeWorldMatrix(*object.modelo, object.pose, static_cast<int>(node))));
			for (const glb::GlbPrimitive& primitive : object.modelo->mallas[mesh].primitivas) {
				const auto found = impl_->glbPrimitives.find(&primitive);
				if (found == impl_->glbPrimitives.end()) continue;
				const GpuGlbPrimitive& gpu = found->second;
				glUniform4f(ph.matAmbient, gpu.color.r, gpu.color.g, gpu.color.b, gpu.color.a);
				glUniform4f(ph.matDiffuse, gpu.color.r, gpu.color.g, gpu.color.b, gpu.color.a);
				glUniform1i(ph.textur, gpu.texture ? GL_TRUE : GL_FALSE);
				glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gpu.texture);
				glBindVertexArray(gpu.vao);
				glDrawElements(GL_TRIANGLES, gpu.indexCount, GL_UNSIGNED_INT, nullptr);
				++counters_.drawCalls; counters_.triangles += static_cast<uint32_t>(gpu.indexCount / 3);
			}
		}
	}
	impl_->DrawRoots(projection * viewGame, glm::vec3(inverseViewGame[3]), impl_->lighting.fogDensity, counters_);
	impl_->BindAccent(ph.accent);
	impl_->DrawFixtures(projection * viewGame,glm::vec3(inverseViewGame[3]),impl_->lighting.fogDensity,counters_);
	glUseProgram(ph.program);
	if (!windowGlass.empty()) {
		std::sort(windowGlass.begin(), windowGlass.end(), [&](const auto& a, const auto& b) {
			return (viewGame * a.matrix)[3].z < (viewGame * b.matrix)[3].z;
		});
		rendering::WindowGlassPass glassPass;
		glUniform1i(ph.worldTiling, GL_FALSE);
		glUniform1i(ph.hasNormalMap, GL_FALSE);
		glUniform1f(ph.dirtStrength, 0.0f);
		glUniform1f(ph.lampScale, 1.0f);
		glUniform1i(ph.materialEmissionFlag, GL_TRUE);
		glUniform1i(ph.textur, GL_TRUE);
		glActiveTexture(GL_TEXTURE0);
		glUniform1f(ph.textureEmission, rendering::menu_storm::GlassGlow(impl_->stormStrength));
		for (const auto& glass : windowGlass) {
			const Batch& batch = *glass.batch;
			glUniformMatrix4fv(ph.model, 1, GL_FALSE, glm::value_ptr(glass.matrix));
			glUniform4f(ph.matEmission, batch.emission.r, batch.emission.g, batch.emission.b, 1.0f);
			glUniform4f(ph.matAmbient, batch.ambient.r, batch.ambient.g, batch.ambient.b, 1.0f);
			glUniform4f(ph.matDiffuse, batch.diffuse.r, batch.diffuse.g, batch.diffuse.b, 1.0f);
			glUniform4f(ph.matSpecular, batch.specular.r, batch.specular.g, batch.specular.b, 1.0f);
			glUniform1f(ph.matShininess, batch.shininess);
			glBindTexture(GL_TEXTURE_2D, batch.textureName);
			glBindVertexArray(batch.vao);
			glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
			++counters_.drawCalls; ++counters_.textureBinds; counters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
		}
		glUniform1f(ph.textureEmission, 0.0f);
	}
	impl_->DrawStainDecals(projection * view, gameToXr_, impl_->headlamp, impl_->headlamp.attenuation,
		impl_->lighting.indirectAmbientBase * impl_->lighting.indirectIntensity, counters_);
	impl_->DrawMazeDecals(projection * view, gameToXr_, impl_->headlamp, impl_->headlamp.attenuation,
		impl_->lighting.indirectAmbientBase * impl_->lighting.indirectIntensity, counters_);
	LogCameraCullSample("shared", cameraCandidates, cameraRejected);
	glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
}

void QuestSceneRenderer::Release()
{
	if (impl_) {
		if (impl_->phong.program) glDeleteProgram(impl_->phong.program);
		if (impl_->phong.zeroBlock) glDeleteBuffers(1, &impl_->phong.zeroBlock);
		impl_->bakedGl.Release();
		impl_->ReleaseInfection();
		impl_->DestroyGpu();
		impl_.reset();
	}
	glb::ClearAnimatedScene(animated_);
	scene_ = {};
	loaded_ = false;
}

} // namespace entornvgi::platform::android
