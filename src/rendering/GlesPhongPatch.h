#pragma once

// Pure text patcher that turns the desktop shader phong_shdrML.{vert,frag} (GLSL 330 core) into the GLSL ES 3.00 text the
// Quest renderer compiles. No GL, no Android headers: a desktop unit test feeds it the real shader files, so an anchor that
// stops matching after a shader edit fails a test (and fails loudly at runtime) instead of silently changing the look.
//
// The shader file itself is never edited for Quest. Everything Quest-specific is spliced in here by exact-string anchors.
// Every anchor is REQUIRED: if one does not match, `text` is empty and `failedAnchors` names it.

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace rendering::gles
{
	// Baked light visibility layout (same sampler NAMES as desktop). Units 0..2 belong to the colour texture, the normal
	// map and the headlamp shadow map; 3 is left free.
	constexpr int kBakedFirstTextureUnit = 4;
	constexpr int kBakedTextureCount = 8;
	constexpr int kBakedRequiredTextureUnits = kBakedFirstTextureUnit + kBakedTextureCount;   // units 0..11 exist
	constexpr std::array<const char*, kBakedTextureCount> kBakedSamplerNames = {
		"uLightVis0", "uLightVis1", "uLightVis2", "uLightVis3",
		"uLightBounce0", "uLightBounce1", "uLightBounce2", "uLightBounce3"};

	// Device limits (GL_MAX_TEXTURE_IMAGE_UNITS, GL_MAX_3D_TEXTURE_SIZE). GLES 3.0 guarantees 16 fragment units and a 256
	// texel 3D size, but the check is explicit so that an odd driver disables the grid instead of corrupting the frame.
	inline bool BakedUnitsAvailable(int maxFragmentTextureUnits) { return maxFragmentTextureUnits >= kBakedRequiredTextureUnits; }
	inline bool BakedGridFitsDevice(int max3dTextureSize, int dimX, int dimY, int dimZ)
	{
		return dimX > 0 && dimY > 0 && dimZ > 0 && dimX <= max3dTextureSize && dimY <= max3dTextureSize && dimZ <= max3dTextureSize;
	}

	struct PhongPatchOptions
	{
		int areaSamples = 1;            // soft-shadow samples per area lamp (desktop: 4)
		bool bakedLighting = false;     // inject ENTORN_BAKED_LIGHTING and the sampler3D support
	};

	struct PhongPatchResult
	{
		std::string text;                           // empty when any anchor failed
		std::vector<std::string> failedAnchors;     // human readable names of the anchors that did not match
		[[nodiscard]] bool ok() const { return !text.empty() && failedAnchors.empty(); }
	};

	// A working tree checked out with CRLF must patch exactly like an LF one (anchors span lines).
	inline std::string NormalizeNewlines(std::string text)
	{
		text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
		return text;
	}

	namespace detail
	{
		inline bool ReplaceOnce(std::string& text, const std::string& from, const std::string& to)
		{
			const auto at = text.find(from);
			if (at != std::string::npos) text.replace(at, from.size(), to);
			return at != std::string::npos;
		}

		// Text after the real "#version" line (header comments before it are dropped: GLES wants #version first).
		inline bool BodyAfterVersion(const std::string& source, std::string& body)
		{
			std::size_t version = source.find("\n#version");
			version = version != std::string::npos ? version + 1 : (source.rfind("#version", 0) == 0 ? 0 : std::string::npos);
			if (version == std::string::npos) return false;
			const std::size_t eol = source.find('\n', version);
			body = eol == std::string::npos ? std::string() : source.substr(eol + 1);
			return true;
		}
	}

	inline PhongPatchResult PatchPhongVertex(const std::string& rawSource)
	{
		using detail::ReplaceOnce;
		PhongPatchResult result;
		std::string body;
		if (!detail::BodyAfterVersion(NormalizeNewlines(rawSource), body)) { result.failedAnchors.push_back("vertex: #version"); return result; }
		// Quest vertex layout: 0 position, 1 normal, 2 uv; colour is a constant generic attribute (3).
		if (!ReplaceOnce(body, "layout (location = 1) in vec4 in_Color;", "layout (location = 3) in vec4 in_Color;")) result.failedAnchors.push_back("vertex: in_Color location");
		if (!ReplaceOnce(body, "layout (location = 2) in vec3 in_Normal;", "layout (location = 1) in vec3 in_Normal;")) result.failedAnchors.push_back("vertex: in_Normal location");
		if (!ReplaceOnce(body, "layout (location = 3) in vec2 in_TexCoord;", "layout (location = 2) in vec2 in_TexCoord;")) result.failedAnchors.push_back("vertex: in_TexCoord location");
		if (result.failedAnchors.empty())
			result.text = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n" + body;
		return result;
	}

	// `nativeFragment` is the original Quest scene shader (QuestShaderSources.h): its local-light helpers and the headlamp
	// comparison lookup are reused so that the shared shader draws the same lamp pools as the native one.
	inline PhongPatchResult PatchPhongFragment(const std::string& rawSource, const std::string& nativeFragmentRaw, const PhongPatchOptions& options)
	{
		const std::string nativeFragment = NormalizeNewlines(nativeFragmentRaw);   // raw-string literals follow the checkout line endings
		using detail::ReplaceOnce;
		PhongPatchResult result;
		const auto fail = [&result](const char* name) { result.failedAnchors.push_back(name); };
		std::string body;
		if (!detail::BodyAfterVersion(NormalizeNewlines(rawSource), body)) { fail("fragment: #version"); return result; }
		std::string preamble = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
		if (options.bakedLighting)
		{
			// Core in GLES 3.0. The define activates the existing #ifdef ENTORN_BAKED_LIGHTING blocks of the shared shader.
			preamble += "precision highp sampler3D;\n#define ENTORN_BAKED_LIGHTING\n";
		}
		// Desktop works in gamma space on raw texels; Quest textures are sRGB (decoded on sampling) and the
		// swapchain re-encodes, so convert at the two boundaries and leave the shader maths untouched.
		preamble += "uniform mat4 uInverseView;\nuniform vec2 uQuestClueLight;\n";
		// Reuse the exact local-light math from the native shader in the GLES adapter.
		const auto first = nativeFragment.find("uniform vec4 uQuestAccentTop;");
		const auto last = nativeFragment.find("out vec4 outColor;", first);
		if (first == std::string::npos || last == std::string::npos) { fail("native fragment: accent block"); return result; }
		preamble += nativeFragment.substr(first, last - first);
		// Keep the desktop format/slots but replace nine manual samples and the collision-box fallback with one GLES comparison lookup.
		if (!ReplaceOnce(body, "uniform sampler2D uFlashlightShadowMap;", "uniform highp sampler2DShadow uFlashlightShadowMap;")) fail("uFlashlightShadowMap declaration");
		const auto shadowFirst = nativeFragment.find("float headlampVisibility(");
		const auto shadowLast = shadowFirst == std::string::npos ? std::string::npos : nativeFragment.find("uniform vec4 uQuestAccentTop;", shadowFirst);
		const auto pcFirst = body.find("float flashlightDepthVisibility(");
		const auto pcLast = pcFirst == std::string::npos ? std::string::npos : body.find("bool segmentoBloqueadoParaRebote(", pcFirst);
		if (shadowFirst == std::string::npos || shadowLast == std::string::npos || pcFirst == std::string::npos || pcLast == std::string::npos)
			fail("flashlightDepthVisibility..segmentoBloqueadoParaRebote span / native headlampVisibility");
		else
			body.replace(pcFirst, pcLast - pcFirst, nativeFragment.substr(shadowFirst, shadowLast - shadowFirst) +
				"float flashlightDepthVisibility(vec3 position, float facing) { "
				"return headlampVisibility(uFlashlightShadowVP * vec4(position,1.0), facing); }\n");
		if (!ReplaceOnce(body, R"(if (portalBlocks(samplePositionWorld, vertexWorldPosition))
                        sampleFatt = 0.0;
                    else if (uFlashlightShadowEnabled)
                        sampleFatt *= flashlightDepthVisibility(vertexWorldPosition, dot(N,L));
                    else sampleFatt *= flashlightVisibility(samplePositionWorld, vertexWorldPosition);)",
			"if (uFlashlightShadowEnabled) sampleFatt *= flashlightDepthVisibility(vertexWorldPosition, dot(N,L)); "
			"else sampleFatt = 0.0;")) fail("headlamp portal/flashlight branch");
		if (!ReplaceOnce(body, "smoothstep(10.0, 13.5, distanceToLight)", "smoothstep(6.0, 9.0, distanceToLight)")) fail("headlamp range smoothstep");
		// Apply the same gamma-space floor to the optional desktop shader, ONLY in its GLES copy.
		if (!ReplaceOnce(body, "FragColor.rgb += vec3(clamp(uTextureEmission, 0.0, 0.35));",
			"FragColor.rgb += vec3(clamp(uTextureEmission, 0.0, 0.35));\n"
			"if (uQuestClueLight.x > 0.0) FragColor.rgb = max(FragColor.rgb, colorT.rgb * uQuestClueLight.x);\n"
			"if (uQuestClueLight.y > 0.0) FragColor.rgb = min(FragColor.rgb, colorT.rgb * uQuestClueLight.y);")) fail("texture emission / clue light");
		if (!ReplaceOnce(body, "fragmentColor.rgb = phongModel(numMaterials, aValor);",
			"fragmentColor.rgb = phongModel(numMaterials, aValor);\n"
			"if (uQuestAccentTop.w > 0.0) { float a = questAccent(vertexWorldPosition, normalize(mat3(uInverseView)*vertexNormalPV)); "
			"vec3 tint = uQuestAccentAxis.w > 0.5 ? vec3(1.0,0.93,0.80) : vec3(0.92,0.98,1.0); "
			"fragmentColor.rgb = max(fragmentColor.rgb, material.diffuse.rgb * tint * a); }")) fail("phongModel call / accent");
		// The 2D gamma wrapper is a macro over texture(): it would capture the 3D lookups too. Give sampler3D its own
		// pass-through overload (grid data is linear 0..255 coverage, never gamma) BEFORE the macro is defined.
		if (options.bakedLighting) preamble += "vec4 gammaTexture(sampler3D s, vec3 uvw) { return texture(s, uvw); }\n";
		preamble += "vec4 gammaTexture(sampler2D s, vec2 uv) { vec4 c = texture(s, uv); return vec4(pow(c.rgb, vec3(0.4545)), c.a); }\n#define texture(s, uv) gammaTexture(s, uv)\n";
		if (!ReplaceOnce(body, "void main ()", "void mainPhong ()")) fail("void main ()");
		// Optional: the current shader derives its inverse view from view3 (no inverse() call left); older versions had one.
		while (ReplaceOnce(body, "inverse(viewMatrix)", "uInverseView")) {}   // computed once per frame on the CPU
		// Hardware profile: soft shadows of area lamps are sampled 4x on desktop; Quest can use fewer samples.
		const int areaSamples = std::clamp(options.areaSamples, 1, 4);
		if (!ReplaceOnce(body, "LightSource[i].areaSource ? 4 : 1", "LightSource[i].areaSource ? " + std::to_string(areaSamples) + " : 1")) fail("area sample count");
		body += "\nvoid main() { mainPhong(); FragColor.rgb = pow(max(FragColor.rgb, vec3(0.0)), vec3(2.2)); }\n";
		if (result.failedAnchors.empty()) result.text = preamble + body;
		return result;
	}
}
