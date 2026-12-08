#include "QuestSceneRenderer.h"
#include "QuestObjParsing.h"
#include "src/physics/PhysicsScene.h"
#include "src/scene/ObjTextureOrientation.h"
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"
#include "src/rendering/HirityGaze.h"

#include <GLES3/gl3.h>
#include "src/rendering/WindowGlassPass.h"
#define STBI_NO_PKM
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/SOIL2/src/stb_image.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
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
constexpr int kMaxLights = 17;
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
	GLuint textureName{};  // resolved once at load; Draw never touches paths or the texture map
};
struct WindowGlassDraw { const Batch* batch; glm::mat4 matrix; };
struct ObjModel { std::vector<Batch> batches; };
struct GpuLight { glm::vec3 position{}, color{}, direction{}, attenuation{}; float outerCos{}, innerCos{}; };
struct GpuGlbPrimitive { GLuint vao{}, vbo{}, ebo{}, texture{}; GLsizei indexCount{}; glm::vec4 color{1.0f}; };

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
out vec3 vWorldPosition;
out vec3 vWorldNormal;
out vec2 vUv;
void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPosition = world.xyz;
    vWorldNormal = normalize(transpose(inverse(mat3(uModel))) * aNormal);
    vUv = aUv;
    gl_Position = uViewProjection * world;
})";

constexpr char kFragmentShader[] = R"(
#version 300 es
precision highp float;
const int MAX_LIGHTS = 17;
in vec3 vWorldPosition;
in vec3 vWorldNormal;
in vec2 vUv;
uniform vec4 uBaseColor;
uniform sampler2D uTexture;
uniform bool uHasTexture;
uniform sampler2D uNormalMap;
uniform bool uHasNormalMap;
uniform float uNormalMapStrength;
uniform bool uWorldTiling;
uniform vec2 uTileSize;
uniform mat4 uXrToGame;  // world tiling must use game coordinates (Z up), as phong_shdrML.vert does
uniform int uLightCount;
uniform vec4 uLightPosition[MAX_LIGHTS];
uniform vec4 uLightColor[MAX_LIGHTS];
uniform vec4 uLightSpot[MAX_LIGHTS]; // direction in XR world, outer cone cosine
uniform vec4 uLightAttenuation[MAX_LIGHTS]; // quadratic, linear, constant, inner cone cosine
uniform vec3 uCameraPosition;
uniform float uFogDensity;
uniform float uDirectScale;
uniform float uAmbientBase;
uniform float uIndirectIntensity;
uniform vec3 uIndirectFloorColor;
uniform vec3 uIndirectSkyColor;
uniform vec3 uMaterialEmission;
out vec4 outColor;
void main() {
    vec3 normal = normalize(vWorldNormal);
    vec2 uv = vUv;
    if (uWorldTiling) {
        vec3 p = (uXrToGame * vec4(vWorldPosition, 1.0)).xyz;
        vec3 n = abs(mat3(uXrToGame) * normal);
        vec2 tile = max(uTileSize, vec2(0.1));
        if (n.z >= n.x && n.z >= n.y) uv = p.xy / tile;
        else if (n.x >= n.y) uv = p.yz / tile;
        else uv = p.xz / tile;
    }
    if (uHasNormalMap) {
        vec3 dp1 = dFdx(vWorldPosition);
        vec3 dp2 = dFdy(vWorldPosition);
        vec2 duv1 = dFdx(uv);
        vec2 duv2 = dFdy(uv);
        float determinant = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(determinant) > 1.0e-8) {
            vec3 tangent = (dp1 * duv2.y - dp2 * duv1.y) / determinant;
            vec3 bitangent = (-dp1 * duv2.x + dp2 * duv1.x) / determinant;
            tangent = normalize(tangent - normal * dot(normal, tangent));
            bitangent = normalize(bitangent - normal * dot(normal, bitangent) - tangent * dot(tangent, bitangent));
            if (dot(cross(tangent, bitangent), normal) < 0.0) bitangent = -bitangent;
            vec3 mapped = texture(uNormalMap, uv).rgb * 2.0 - 1.0;
            mapped.xy *= clamp(uNormalMapStrength, 0.0, 1.0);
            normal = normalize(mat3(tangent, bitangent, normal) * normalize(mapped));
        }
    }
    vec4 base = uBaseColor;
    if (uHasTexture) base *= texture(uTexture, uv);
    // Quest atmosphere: cheap, full-resolution approximation of desktop Phong.
    // XR has Y-up. Keep nonzero local fill so clues are readable in the dark.
    float hemi = clamp(normal.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 indirectColor = mix(uIndirectFloorColor, uIndirectSkyColor, hemi);
    vec3 illumination = vec3(0.075 + 0.075 * hemi) + indirectColor * uAmbientBase;
    float nearbyLamp = 0.0;
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        if (i >= uLightCount) break;
        vec3 delta = uLightPosition[i].xyz - vWorldPosition;
        float d = max(length(delta), 0.02);
        // Keep lamps local. This is not a shadow-map or portal occlusion pass.
        if (d >= 11.0) continue;
        vec3 L = delta / d;
        vec4 spot = uLightSpot[i];
        vec4 coeff = uLightAttenuation[i];
        float cone = smoothstep(spot.w, coeff.w, dot(-L, spot.xyz));
        float rangeFade = 1.0 - smoothstep(7.0, 11.0, d);
        float attenuation = rangeFade / max(coeff.z + coeff.y * d + coeff.x * d * d, 0.01);
        float diffuse = max(dot(normal, L), 0.0);
        illumination += clamp(uLightColor[i].rgb * diffuse * cone * attenuation, 0.0, 1.0) * uDirectScale;
        nearbyLamp = max(nearbyLamp, (1.0 - smoothstep(2.0, 7.0, d)) * clamp(attenuation, 0.0, 1.0));
    }
    illumination += indirectColor * uIndirectIntensity * nearbyLamp * (0.45 + 0.55 * hemi);
    // Match the gamma-space lighting of desktop while retaining sRGB textures.
    // Soft compression only for bright overlaps; leave normal lamp highlights visible.
    illumination = illumination / (vec3(1.0) + 0.28 * illumination);
    vec3 linearColor = base.rgb * pow(max(illumination, vec3(0.0)), vec3(2.2));
    linearColor += pow(clamp(uMaterialEmission, 0.0, 1.0), vec3(2.2));
    // Same scene fog as PC: first three metres clear; distance from each real eye.
    float clear = exp(-uFogDensity * max(length(vWorldPosition - uCameraPosition) - 3.0, 0.0));
    vec3 fogLinear = vec3(0.00109, 0.00170, 0.00386); // PC gamma fog (0.045, 0.055, 0.080)
    outColor = vec4(mix(fogLinear, linearColor, clear), base.a);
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
	GLuint program{};
	// Shared desktop shader (phong_shdrML) state.
	struct PhongLightLocations { GLint on, position, diffuse, specular, attenuation, restricted, spotDirection, spotCos, spotInner, spotExp, area, axisU, axisV, halfSize; };
	struct Phong {
		GLuint program{}, zeroBlock{};
		bool ready{};
		GLint inverseView{-1}, projection{-1}, view{-1}, model{-1}, texture0{-1}, textur{-1}, flagInvertY{-1}, worldTiling{-1}, worldTileSize{-1}, normalMap{-1}, hasNormalMap{-1}, normalMapStrength{-1}, fixedLight{-1}, swMaterial{-1},
			swIntensity{-1}, ambient{-1}, materialEmissionFlag{-1}, modulate{-1}, matEmission{-1}, matAmbient{-1}, matDiffuse{-1}, matSpecular{-1}, matShininess{-1},
			dirtStrength{-1}, dirtScale{-1}, dirtSeed{-1}, lampScale{-1};
		PhongLightLocations lights[kMaxLights]{};
	} phong;
	rendering::SceneLighting lighting;
	std::vector<rendering::SceneLight> sceneLights;
	GLint xrToGame{-1}, viewProjection{-1}, model{-1}, color{-1}, texture{-1}, hasTexture{-1}, normalTexture{-1}, hasNormalMap{-1}, normalMapStrength{-1}, worldTiling{-1}, tileSize{-1}, lightCount{-1};
	std::array<GLint, kMaxLights> lightPositions{}, lightColors{}, lightSpots{}, lightAttenuations{};
	GLint cameraPosition{-1}, fogDensity{-1}, directScale{-1}, ambientBase{-1}, indirectIntensity{-1},
		indirectFloorColor{-1}, indirectSkyColor{-1}, materialEmission{-1};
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
		std::array<const ObjModel*, 13> hirityFaces{}; };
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

	static DecodedTexture DecodeTexture(const std::filesystem::path& path)
	{
		DecodedTexture out;
		out.key = path.string();
		out.name = path.filename().string();
		const auto start = PerfClock::now();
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

	GLuint LoadTexture(const std::filesystem::path& path, bool srgb = true)
	{
		const std::string key = path.string() + (srgb ? "#srgb" : "#linear");
		if (auto found = textures.find(key); found != textures.end()) return found->second;
		DecodedTexture decoded = DecodeTexture(path);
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
					DecodedTexture decoded = DecodeTexture(pending[i]);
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
	const GLuint fragment = Compile(GL_FRAGMENT_SHADER, kFragmentShader, shaderError);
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
	impl->model = glGetUniformLocation(impl->program, "uModel");
	impl->color = glGetUniformLocation(impl->program, "uBaseColor");
	impl->texture = glGetUniformLocation(impl->program, "uTexture");
	impl->hasTexture = glGetUniformLocation(impl->program, "uHasTexture");
	impl->normalTexture = glGetUniformLocation(impl->program, "uNormalMap");
	impl->hasNormalMap = glGetUniformLocation(impl->program, "uHasNormalMap");
	impl->normalMapStrength = glGetUniformLocation(impl->program, "uNormalMapStrength");
	impl->worldTiling = glGetUniformLocation(impl->program, "uWorldTiling");
	impl->tileSize = glGetUniformLocation(impl->program, "uTileSize");
	impl->xrToGame = glGetUniformLocation(impl->program, "uXrToGame");
	impl->lightCount = glGetUniformLocation(impl->program, "uLightCount");
	impl->cameraPosition = glGetUniformLocation(impl->program, "uCameraPosition");
	impl->fogDensity = glGetUniformLocation(impl->program, "uFogDensity");
	impl->directScale = glGetUniformLocation(impl->program, "uDirectScale");
	impl->ambientBase = glGetUniformLocation(impl->program, "uAmbientBase");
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
		const auto replaceOnce = [](std::string& text, const std::string& from, const std::string& to) {
			const auto at = text.find(from);
			if (at != std::string::npos) text.replace(at, from.size(), to);
			return at != std::string::npos;
		};
		const auto toGles = [&](std::string source, bool fragment) {
			// GLES requires #version first: drop the header comments and keep the body after the real directive.
			std::size_t version = source.find("\n#version");
			version = version != std::string::npos ? version + 1 : (source.rfind("#version", 0) == 0 ? 0 : std::string::npos);
			if (version == std::string::npos) return std::string();
			const std::size_t eol = source.find('\n', version);
			std::string body = eol == std::string::npos ? std::string() : source.substr(eol + 1);
			std::string preamble = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
			if (fragment) {
				// Desktop works in gamma space on raw texels; Quest textures are sRGB (decoded on sampling) and the
				// swapchain re-encodes, so convert at the two boundaries and leave the shader maths untouched.
				preamble += "uniform mat4 uInverseView;\n";
				preamble += "vec4 gammaTexture(sampler2D s, vec2 uv) { vec4 c = texture(s, uv); return vec4(pow(c.rgb, vec3(0.4545)), c.a); }\n#define texture(s, uv) gammaTexture(s, uv)\n";
				replaceOnce(body, "void main ()", "void mainPhong ()");
				while (replaceOnce(body, "inverse(viewMatrix)", "uInverseView")) {}   // computed once per frame on the CPU
				// Hardware profile: soft shadows of area lamps are sampled 4x on desktop; Quest can use fewer samples.
				char samples[PROP_VALUE_MAX] = {};
				const int areaSamples = __system_property_get("debug.escapetheuab.areasamples", samples) > 0 ? std::clamp(std::atoi(samples), 1, 4) : kDefaultAreaSamples;
				replaceOnce(body, "LightSource[i].areaSource ? 4 : 1", "LightSource[i].areaSource ? " + std::to_string(areaSamples) + " : 1");
				__android_log_print(ANDROID_LOG_INFO, kTag, "Shared shader profile: %d area-light sample(s) per lamp", areaSamples);
				body += "\nvoid main() { mainPhong(); FragColor.rgb = pow(max(FragColor.rgb, vec3(0.0)), vec3(2.2)); }\n";
			} else {
				// Quest vertex layout: 0 position, 1 normal, 2 uv; colour is a constant generic attribute (3).
				replaceOnce(body, "layout (location = 1) in vec4 in_Color;", "layout (location = 3) in vec4 in_Color;");
				replaceOnce(body, "layout (location = 2) in vec3 in_Normal;", "layout (location = 1) in vec3 in_Normal;");
				replaceOnce(body, "layout (location = 3) in vec2 in_TexCoord;", "layout (location = 2) in vec2 in_TexCoord;");
			}
			return preamble + body;
		};
		const std::string vertexSource = toGles(readShader("phong_shdrML.vert"), false), fragmentSource = toGles(readShader("phong_shdrML.frag"), true);
		if (vertexSource.empty() || fragmentSource.empty()) {
			__android_log_print(ANDROID_LOG_WARN, kTag, "Shared shader: phong_shdrML sources are not in the bundle; using the Quest shader");
		} else {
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
					ph.inverseView = U("uInverseView"); ph.projection = U("projectionMatrix"); ph.view = U("viewMatrix"); ph.model = U("modelMatrix"); ph.texture0 = U("texture0");
					ph.textur = U("textur"); ph.flagInvertY = U("flag_invert_y"); ph.worldTiling = U("uWorldTiling"); ph.worldTileSize = U("uWorldTileSize");
					ph.normalMap = U("uNormalMap"); ph.hasNormalMap = U("uHasNormalMap");
					ph.normalMapStrength = U("uNormalMapStrength");
					ph.fixedLight = U("fixedLight"); ph.swMaterial = U("sw_material"); ph.swIntensity = U("sw_intensity"); ph.ambient = U("LightModelAmbient");
					ph.materialEmissionFlag = U("uMaterialEmission"); ph.modulate = U("modulate");
					ph.matEmission = U("material.emission"); ph.matAmbient = U("material.ambient"); ph.matDiffuse = U("material.diffuse");
					ph.matSpecular = U("material.specular"); ph.matShininess = U("material.shininess");
					ph.dirtStrength = U("uDirtStrength"); ph.dirtScale = U("uDirtScale"); ph.dirtSeed = U("uDirtSeed"); ph.lampScale = U("uLampEmissionScale");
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
					__android_log_print(ANDROID_LOG_INFO, kTag, "Shared shader: phong_shdrML %s on GLES", ph.ready ? "READY" : "linked with GL errors");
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
	for (auto& [path, model] : animated_.modelos) {
		(void)path;
		for (glb::GlbMesh& mesh : model.mallas) for (glb::GlbPrimitive& primitive : mesh.primitivas) {
			if (primitive.posiciones.empty() || primitive.indices.empty()) continue;
			std::vector<float> vertices;
			vertices.reserve(primitive.posiciones.size() * 8);
			for (std::size_t i = 0; i < primitive.posiciones.size(); ++i) {
				const auto& p = primitive.posiciones[i]; const auto& n = primitive.normales[i];
				const glm::vec2 uv = i < primitive.texcoords.size() ? primitive.texcoords[i] : glm::vec2(0.0f);
				vertices.insert(vertices.end(), {p.x,p.y,p.z,n.x,n.y,n.z,uv.x,uv.y});
			}
			GpuGlbPrimitive gpu;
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

	for (auto& [path, model] : impl->models) {
		(void)path;
		for (Batch& batch : model.batches)
			if (!batch.texture.empty()) batch.textureName = impl->LoadTexture(batch.texture);
	}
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
		Impl::DrawItem item{&found->second, i, overrideTexture, hasOverride, overrideNormalTexture, {}, {}};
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

	impl->lighting = rendering::LightingFromScene(loadedScene);
	// The scene already stores the intended direct-light exposure (0.56 in the current laboratory).
	impl->lighting.directLightScale = loadedScene.directSceneLightScale;
	impl->sceneLights = rendering::BuildSceneLights(loadedScene.objetos, true);
	for (const auto& light : impl->sceneLights) {
		impl->lights.push_back({glm::vec3(light.position), glm::vec3(light.diffuse),
			light.spotDirection, light.attenuation, light.spotCosCutoff, light.spotInnerCosCutoff});
	}
	__android_log_print(ANDROID_LOG_INFO, kTag,
		"Quest atmosphere: %zu lamps, directScale=%.2f, indirect=%.2f, fog=%.3f",
		impl->lights.size(), impl->lighting.directLightScale, impl->lighting.indirectIntensity, impl->lighting.fogDensity);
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

	const glm::vec3 look = loadedScene.spawn.direccion;
	const float yaw = glm::atan(look.y, look.x);
	glm::mat4 sceneFromGame = glm::rotate(glm::mat4(1.0f), -glm::half_pi<float>() - yaw, glm::vec3(0, 0, 1));
	const glm::vec3 spawnEye = loadedScene.spawn.pies + glm::vec3(0, 0, 1.7f);
	sceneFromGame = glm::translate(sceneFromGame, -spawnEye);
	gameToXr_ = glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1, 0, 0)) * sceneFromGame;
	impl->gameToXr_ = gameToXr_;
	scene_ = std::move(loadedScene);
	scenePath_ = scenePath;
	impl_ = std::move(impl);
	loaded_ = true;
	return true;
}

void QuestSceneRenderer::Update(float deltaSeconds)
{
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

void QuestSceneRenderer::Draw(const glm::mat4& viewProjection, const ::physics::PhysicsScene* physicsScene,
	const glm::mat4* projection, const glm::mat4* view)
{
	if (!loaded_ || !impl_) return;
	counters_.Reset();
	if (sharedShader_ && impl_->phong.ready && projection && view) { DrawShared(*projection, *view, physicsScene); return; }
	glUseProgram(impl_->program);
	const auto& lighting = impl_->lighting;
	const glm::vec3 eye = view ? glm::vec3(glm::inverse(*view)[3]) : glm::vec3(0.0f);
	glUniform3fv(impl_->cameraPosition, 1, glm::value_ptr(eye));
	glUniform1f(impl_->fogDensity, view ? lighting.fogDensity : 0.0f);
	glUniform1f(impl_->directScale, lighting.directLightScale);
	glUniform1f(impl_->ambientBase, lighting.indirectAmbientBase);
	glUniform1f(impl_->indirectIntensity, lighting.indirectIntensity);
	glUniform3fv(impl_->indirectFloorColor, 1, glm::value_ptr(lighting.indirectFloorColor));
	glUniform3fv(impl_->indirectSkyColor, 1, glm::value_ptr(lighting.indirectSkyColor));
	glUniform3f(impl_->materialEmission, 0.0f, 0.0f, 0.0f);
	glUniform1i(impl_->lightCount, static_cast<GLint>(impl_->lights.size()));
	for (std::size_t i = 0; i < impl_->lights.size(); ++i) {
		const glm::vec3 worldPosition = glm::vec3(gameToXr_ * glm::vec4(impl_->lights[i].position, 1.0f));
		const GLint positionLocation = impl_->lightPositions[i], colorLocation = impl_->lightColors[i];
		if (positionLocation >= 0) glUniform4f(positionLocation, worldPosition.x, worldPosition.y, worldPosition.z, 1.0f);
		if (colorLocation >= 0) glUniform4f(colorLocation, impl_->lights[i].color.r, impl_->lights[i].color.g, impl_->lights[i].color.b, 1.0f);
		const auto& light = impl_->lights[i];
		const glm::vec3 direction = glm::normalize(glm::mat3(gameToXr_) * light.direction);
		glUniform4f(impl_->lightSpots[i], direction.x, direction.y, direction.z, light.outerCos);
		glUniform4f(impl_->lightAttenuations[i], light.attenuation.x, light.attenuation.y, light.attenuation.z, light.innerCos);
	}
	glUniformMatrix4fv(impl_->viewProjection, 1, GL_FALSE, glm::value_ptr(viewProjection));
	{ const glm::mat4 xrToGame = glm::inverse(gameToXr_); glUniformMatrix4fv(impl_->xrToGame, 1, GL_FALSE, glm::value_ptr(xrToGame)); }
	glActiveTexture(GL_TEXTURE0);
	glUniform1i(impl_->texture, 0);
	glUniform1i(impl_->normalTexture, 1);
	GLuint boundTexture = ~0u;
	std::vector<WindowGlassDraw> windowGlass;
	for (const auto& item : impl_->drawItems) {
		if (physicsScene && !physicsScene->IsObjectEnabled(static_cast<int>(item.objectIndex))) continue;
		const SceneObject& object = scene_.objetos[item.objectIndex];
		glm::mat4 gameModel = physicsScene
			? physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object)
			: ObjectMatrix(object);
		const ObjModel* drawModel = item.model;
		if (const ObjModel* face = item.hirityFaces[static_cast<std::size_t>(std::clamp(hirityFace_, 0, 12))]) {
			drawModel = face;
			gameModel = rendering::BlendHirityGaze(gameModel, hirityGaze_, hirityGazeWeight_);
		}
		++counters_.objectsDrawn;
		const glm::vec2 tile = item.hasOverride ? object.material.tileSize : glm::vec2(1.0f);
		glUniform1i(impl_->worldTiling, item.hasOverride ? GL_TRUE : GL_FALSE);
		glUniform2f(impl_->tileSize, tile.x, tile.y);
		glUniform1i(impl_->hasNormalMap, item.overrideNormalTexture ? GL_TRUE : GL_FALSE);
		glUniform1f(impl_->normalMapStrength, object.material.presente ? object.material.normalStrength : 1.0f);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, item.overrideNormalTexture);
		glActiveTexture(GL_TEXTURE0);
		const std::size_t instances = item.sectionMatrices.empty() ? 1 : item.sectionMatrices.size();
		for (std::size_t instance = 0; instance < instances; ++instance) {
			const glm::mat4 worldModel = gameToXr_ * (item.sectionMatrices.empty() ? gameModel : item.sectionMatrices[instance]);
			glUniformMatrix4fv(impl_->model, 1, GL_FALSE, glm::value_ptr(worldModel));
			for (const Batch& batch : drawModel->batches) {
				if (batch.materialName == "escape_window_glass") {
					if (batch.textureName) windowGlass.push_back({&batch, worldModel});
					continue;
				}
				const GLuint textureName = item.hasOverride ? item.overrideTexture : batch.textureName;
				glUniform1i(impl_->hasTexture, textureName ? GL_TRUE : GL_FALSE);
				glUniform4f(impl_->color, batch.diffuse.r, batch.diffuse.g, batch.diffuse.b, 1.0f);
				const glm::vec3 emission = batch.emission * rendering::LampEmissionScale(object, true);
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
	}
	glUniform3f(impl_->materialEmission, 0.0f, 0.0f, 0.0f);
	glUniformMatrix4fv(impl_->viewProjection, 1, GL_FALSE, glm::value_ptr(viewProjection));
	for (const glb::AnimatedObject& object : animated_.objetos) {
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
	if (!windowGlass.empty()) {
		if (view) std::sort(windowGlass.begin(), windowGlass.end(), [&](const auto& a, const auto& b) {
			return ((*view) * a.matrix)[3].z < ((*view) * b.matrix)[3].z;
		});
		rendering::WindowGlassPass glassPass;
		glUniform1i(impl_->worldTiling, GL_FALSE);
		glUniform1i(impl_->hasNormalMap, GL_FALSE);
		glUniform1i(impl_->hasTexture, GL_TRUE);
		glActiveTexture(GL_TEXTURE0);
		for (const auto& glass : windowGlass) {
			const Batch& batch = *glass.batch;
			glUniformMatrix4fv(impl_->model, 1, GL_FALSE, glm::value_ptr(glass.matrix));
			glUniform4f(impl_->color, batch.diffuse.r, batch.diffuse.g, batch.diffuse.b, 1.0f);
			glBindTexture(GL_TEXTURE_2D, batch.textureName);
			glBindVertexArray(batch.vao);
			glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
			++counters_.drawCalls; ++counters_.textureBinds; counters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
		}
	}
	glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
}

uint64_t QuestSceneRenderer::TextureBytes() const { return impl_ ? impl_->textureBytes : 0; }

void QuestSceneRenderer::DrawShared(const glm::mat4& projection, const glm::mat4& view, const ::physics::PhysicsScene* physicsScene)
{
	auto& ph = impl_->phong;
	// The shader sees GAME space (Z up): lights, tiling, occluders and fog are the desktop maths unchanged.
	const glm::mat4 viewGame = view * gameToXr_;
	glUseProgram(ph.program);
	if (ph.zeroBlock) {
		const auto doors = rendering::BuildAnimatedOccluders(scene_.animados, animated_);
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
	glActiveTexture(GL_TEXTURE0);
	glUniform1i(ph.normalMap, 1);
	GLuint boundTexture = ~0u;
	std::vector<WindowGlassDraw> windowGlass;
	glVertexAttrib4f(3, 1.0f, 1.0f, 1.0f, 1.0f);   // in_Color (constant; sw_material uses the MTL colours)
	glUniform1i(ph.materialEmissionFlag, GL_TRUE);
	for (const auto& item : impl_->drawItems) {
		if (physicsScene && !physicsScene->IsObjectEnabled(static_cast<int>(item.objectIndex))) continue;
		const SceneObject& object = scene_.objetos[item.objectIndex];
		glm::mat4 gameModel = physicsScene ? physicsScene->VisualMatrixOf(static_cast<int>(item.objectIndex), object) : ObjectMatrix(object);
		const ObjModel* drawModel = item.model;
		if (const ObjModel* face = item.hirityFaces[static_cast<std::size_t>(std::clamp(hirityFace_, 0, 12))]) {
			drawModel = face;
			gameModel = rendering::BlendHirityGaze(gameModel, hirityGaze_, hirityGazeWeight_);
		}
		++counters_.objectsDrawn;
		glUniform1i(ph.worldTiling, object.material.presente ? GL_TRUE : GL_FALSE);
		glUniform1i(ph.hasNormalMap, item.overrideNormalTexture ? GL_TRUE : GL_FALSE);
		glUniform1f(ph.normalMapStrength, object.material.presente ? object.material.normalStrength : 1.0f);
		glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, item.overrideNormalTexture); glActiveTexture(GL_TEXTURE0);
		glUniform2f(ph.worldTileSize, object.material.tileSize.x, object.material.tileSize.y);
		glUniform1f(ph.dirtStrength, object.material.dirtStrength);
		glUniform1f(ph.dirtScale, object.material.dirtScale);
		glUniform1f(ph.dirtSeed, object.material.dirtSeed);
		glUniform1f(ph.lampScale, rendering::LampEmissionScale(object, true));
		const std::size_t instances = item.sectionMatrices.empty() ? 1 : item.sectionMatrices.size();
		for (std::size_t instance = 0; instance < instances; ++instance) {
			const glm::mat4& model = item.sectionMatrices.empty() ? gameModel : item.sectionMatrices[instance];
			glUniformMatrix4fv(ph.model, 1, GL_FALSE, glm::value_ptr(model));
			for (const Batch& batch : drawModel->batches) {
				if (batch.materialName == "escape_window_glass") {
					if (batch.textureName) windowGlass.push_back({&batch, model});
					continue;
				}
				const GLuint textureName = item.hasOverride ? item.overrideTexture : batch.textureName;
				glUniform1i(ph.textur, textureName ? GL_TRUE : GL_FALSE);
				glUniform4f(ph.matEmission, batch.emission.r, batch.emission.g, batch.emission.b, 1.0f);
				glUniform4f(ph.matAmbient, batch.ambient.r, batch.ambient.g, batch.ambient.b, 1.0f);
				glUniform4f(ph.matDiffuse, batch.diffuse.r, batch.diffuse.g, batch.diffuse.b, 1.0f);
				glUniform4f(ph.matSpecular, batch.specular.r, batch.specular.g, batch.specular.b, 1.0f);
				glUniform1f(ph.matShininess, object.material.presente ? rendering::ShininessFromRoughness(object.material.roughness) : batch.shininess);
				if (textureName != boundTexture) { glBindTexture(GL_TEXTURE_2D, textureName); boundTexture = textureName; ++counters_.textureBinds; }
				glBindVertexArray(batch.vao);
				glDrawArrays(GL_TRIANGLES, 0, batch.vertexCount);
				++counters_.drawCalls; counters_.triangles += static_cast<uint32_t>(batch.vertexCount / 3);
			}
		}
	}
	// Animated GLB (doors): desktop draws them with flat material colours and no textures.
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
	}
	glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
}

void QuestSceneRenderer::Release()
{
	if (impl_) {
		if (impl_->phong.program) glDeleteProgram(impl_->phong.program);
		if (impl_->phong.zeroBlock) glDeleteBuffers(1, &impl_->phong.zeroBlock);
		impl_->DestroyGpu();
		impl_.reset();
	}
	glb::ClearAnimatedScene(animated_);
	scene_ = {};
	loaded_ = false;
}

} // namespace entornvgi::platform::android
