// Pure-logic tests for the Quest baked-lighting port: the GLES shader patcher (against the REAL shader files, so an
// anchor that stops matching fails here), the platform-independent shipped-grid key, and the grid life cycle
// (shipped -> cache -> bake, invalidation, slot -> channel). No GL, no Android.
#include "src/platform/android/QuestShaderSources.h"
#include "src/rendering/BakedLightingController.h"
#include "src/rendering/GlesPhongPatch.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

#ifndef ESCAPETHEUAB_SOURCE_DIR
#error "ESCAPETHEUAB_SOURCE_DIR must be defined by CMake"
#endif

namespace
{
	int failures = 0;
	void check(bool condition, const std::string& message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}

	std::string readBinary(const std::filesystem::path& path)
	{
		std::ifstream file(path, std::ios::binary);
		std::ostringstream text; text << file.rdbuf();
		return text.str();
	}

	template <class Predicate>
	bool waitFor(rendering::BakedLightingController& controller, const std::vector<SceneObject>& objects, Predicate done, double seconds = 120.0)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
		while (std::chrono::steady_clock::now() < deadline)
		{
			controller.Update(objects);
			if (done()) return true;
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
		return false;
	}

	std::size_t count(const std::string& text, const std::string& needle)
	{
		std::size_t n = 0;
		for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size())) ++n;
		return n;
	}
}

int main()
{
	using namespace rendering;
	const std::filesystem::path root = ESCAPETHEUAB_SOURCE_DIR;
	const std::string kNative = entornvgi::platform::android::kQuestFragmentShader;

	// ---- GLES patcher against the real shader (read in binary: a CRLF working tree must patch like an LF one) ----
	const std::string fragSource = readBinary(root / "assets/shaders/phong_shdrML.frag");
	const std::string vertSource = readBinary(root / "assets/shaders/phong_shdrML.vert");
	check(!fragSource.empty() && !vertSource.empty(), "shader sources are readable");
	const gles::PhongPatchResult vertex = gles::PatchPhongVertex(vertSource);
	check(vertex.ok(), "vertex anchors match the real phong_shdrML.vert");
	for (const auto& name : vertex.failedAnchors) std::cerr << "  vertex anchor: " << name << '\n';
	for (const bool baked : {false, true})
	{
		const gles::PhongPatchResult fragment = gles::PatchPhongFragment(fragSource, kNative, {1, baked});
		check(fragment.ok(), std::string("every fragment anchor matches the real phong_shdrML.frag (baked=") + (baked ? "true" : "false") + ")");
		for (const auto& name : fragment.failedAnchors) std::cerr << "  fragment anchor: " << name << '\n';
		const std::string& text = fragment.text;
		check(text.rfind("#version 300 es\n", 0) == 0, "patched fragment starts with the GLES version directive");
		check(text.find('\r') == std::string::npos, "patched fragment is LF only");
		check(count(text, "#define ENTORN_BAKED_LIGHTING") == (baked ? 1u : 0u), "ENTORN_BAKED_LIGHTING is injected exactly when requested");
		check((text.find("precision highp sampler3D;") != std::string::npos) == baked, "sampler3D precision only in the baked variant");
		const std::size_t overload = text.find("vec4 gammaTexture(sampler3D");
		const std::size_t macro = text.find("#define texture(s, uv) gammaTexture(s, uv)");
		check(macro != std::string::npos, "gamma macro is present");
		if (baked) check(overload != std::string::npos && overload < macro, "the sampler3D gamma overload is defined BEFORE the texture() macro");
		else check(overload == std::string::npos, "no 3D overload without the grid");
		check(text.find("#version 330") == std::string::npos, "no desktop version directive survives");
		check(count(text, "void main()") == 1, "single GLES main wrapper");
		if (baked)
			for (const char* sampler : gles::kBakedSamplerNames)
				check(text.find(std::string("uniform sampler3D ") + sampler + ";") != std::string::npos, std::string("the shader declares ") + sampler);
	}
	{	// CRLF checkout == LF checkout; baked=false text is independent of the baked machinery
		std::string crlf;
		for (const char c : fragSource) { if (c == '\n' && (crlf.empty() || crlf.back() != '\r')) crlf += '\r'; crlf += c; }
		check(gles::PatchPhongFragment(crlf, kNative, {1, true}).text == gles::PatchPhongFragment(fragSource, kNative, {1, true}).text, "CRLF and LF sources patch identically");
		check(gles::PatchPhongFragment(fragSource, kNative, {1, false}).text.find("areaSource ? 1 : 1") != std::string::npos, "area samples reach the shader");
		check(gles::PatchPhongFragment(fragSource, kNative, {9, false}).text.find("areaSource ? 4 : 1") != std::string::npos, "area samples are clamped to 4");
	}
	{	// A shader edit that moves an anchor must fail loudly, naming it, and produce no text
		std::string edited = fragSource;
		const std::string anchor = "smoothstep(10.0, 13.5, distanceToLight)";
		const std::size_t at = edited.find(anchor);
		check(at != std::string::npos, "the headlamp range anchor exists in the real shader");
		if (at != std::string::npos) edited.replace(at, anchor.size(), "smoothstep(11.0, 13.5, distanceToLight)");
		const gles::PhongPatchResult broken = gles::PatchPhongFragment(edited, kNative, {1, true});
		check(!broken.ok() && broken.text.empty() && !broken.failedAnchors.empty(), "a moved anchor yields no shader text");
		bool named = false;
		for (const auto& name : broken.failedAnchors) named = named || name.find("headlamp range") != std::string::npos;
		check(named, "the failing anchor is named");
		check(!gles::PatchPhongFragment("not a shader", kNative, {1, false}).ok(), "text without #version is rejected");
		check(!gles::PatchPhongVertex("void main(){}").ok(), "vertex without #version is rejected");
	}
	check(gles::kBakedFirstTextureUnit > 2 && gles::kBakedRequiredTextureUnits == 12, "grid units do not collide with colour(0), normal(1), shadow(2)");
	check(gles::BakedUnitsAvailable(16) && gles::BakedUnitsAvailable(12) && !gles::BakedUnitsAvailable(8), "unit capability check");
	check(gles::BakedGridFitsDevice(256, 129, 205, 25) && !gles::BakedGridFitsDevice(128, 129, 205, 25) && !gles::BakedGridFitsDevice(256, 0, 1, 1), "3D size capability check");
	{	// the shipped shader must declare the grid under the define only, so Quest-without-define and desktop stay identical
		check(fragSource.find("#ifdef ENTORN_BAKED_LIGHTING") != std::string::npos, "the shared shader keeps the baked path behind ENTORN_BAKED_LIGHTING");
	}

	// ---- keys ----
	check(ShippedGridKey("abc") == 0xa07ef89b13c592d3ull, "the shipped key is plain FNV-1a over version, parameters and bytes (cross-checked in Python)");
	check(ShippedGridKey("abc") != ShippedGridKey("abd") && ShippedGridKey("abc") != ShippedGridKey("abc", 0.25f), "the shipped key follows the scene bytes and the bake parameters");
	{
		const GridMemory m = GridTextureBytes({128, 200, 24});
		check(m.fineBytes == 128u * 200u * 24u * 16u, "fine texture bytes = voxels x 4 textures x RGBA8");
		check(m.bounceBytes == 64u * 100u * 12u * 16u && m.total() == m.fineBytes + m.bounceBytes, "bounce grid is half resolution on every axis (one eighth of the bytes)");
	}

	// ---- life cycle on the real scene ----
	const std::filesystem::path scenePath = root / "assets/scenes/aula_informatica_calibrada.json";
	SceneData scene;
	std::string error;
	if (!LoadSceneDataJson(scenePath, scene, error)) { std::cerr << "FAIL: scene: " << error << '\n'; return 1; }
	const std::vector<SceneObject>& objects = scene.objetos;
	const OccluderSet occluders = BuildOccluders(objects);
	const std::vector<rendering::SceneLight> declared = BuildDeclaredLamps(objects);
	const std::size_t baked = std::min<std::size_t>(declared.size(), kBakedLampChannels);
	check(baked > 0, "the scene declares lamps");
	const std::filesystem::path temp = std::filesystem::temp_directory_path() / "etuab_quest_baked_test";
	std::filesystem::remove_all(temp);

	// A "desktop-generated" shipped grid: baked here, saved under the scene key, with lamp keys that this process would
	// never compute (another CPU hashes different float bits) to prove they are rewritten locally.
	const std::uint64_t shippedKey = ShippedGridKey(gles::NormalizeNewlines(readBinary(scenePath)));
	LightVisibilityGrid reference = BakeLightVisibility(occluders, declared, kBakeVoxel, kBakeMaxVoxels, 8);
	check(reference.valid, "reference grid bakes");
	{
		LightVisibilityGrid foreign = reference;
		for (auto& key : foreign.lampKeys) key = key ? key ^ 0xdeadbeefull : 0;
		check(SaveLightVisibility(temp / "assets" / kShippedGridDirectory, shippedKey, foreign), "shipped grid file is written");
	}
	{	// 1. shipped grid wins, never bakes (allowBake=false proves it), and its channels are re-keyed locally
		BakedLightingController controller;
		BakedLightingController::Options options;
		options.shippedDirectory = temp / "assets" / kShippedGridDirectory; options.shippedKey = shippedKey; options.allowBake = false;
		controller.Configure(options);
		check(waitFor(controller, objects, [&] { return controller.GridValid(); }), "shipped grid becomes valid without baking");
		check(controller.GridSource() == BakedLightingController::Source::Shipped, "source is the shipped grid");
		check(controller.Grid() && controller.Grid()->texels == reference.texels && controller.Grid()->bounce == reference.bounce, "shipped data equals the baked reference bit for bit");
		const std::vector<rendering::SceneLight> lit = BuildSceneLights(objects, true);
		const auto table = controller.ChannelTable(lit);
		bool slotsOk = true;
		for (int slot = 0; slot < kFirstSceneLightSlot; ++slot) slotsOk = slotsOk && table[static_cast<std::size_t>(slot)] == -1;
		check(slotsOk, "slots 0..3 never use the grid");
		for (std::size_t j = 0; j < lit.size(); ++j)
		{
			std::size_t channel = declared.size();
			for (std::size_t k = 0; k < declared.size(); ++k) if (LampGeometryKey(declared[k]) == LampGeometryKey(lit[j])) channel = k;
			const int expected = channel < baked ? static_cast<int>(channel) : -1;
			check(table[static_cast<std::size_t>(kFirstSceneLightSlot) + j] == expected, "slot " + std::to_string(kFirstSceneLightSlot + j) + " maps to the channel of its lamp");
		}
		const std::uint64_t generation = controller.Generation();
		// 2. runtime-only lamp state never touches the grid
		std::vector<SceneObject> tweaked = objects;
		for (SceneObject& object : tweaked) if (object.luz.presente) { object.luz.color *= 0.3f; object.luz.intensidad *= 0.5f; object.luz.encendida = !object.luz.encendida; }
		controller.Update(tweaked);
		check(controller.GridValid() && !controller.Baking() && controller.Generation() == generation, "colour, intensity and on/off changes neither drop nor rebuild the grid");
		// 3. one lamp edited: only its channel falls back to the exact path, the rest keeps the grid, a rebuild starts
		std::vector<SceneObject> moved = objects;
		std::size_t movedIndex = moved.size();
		for (std::size_t i = 0; i < moved.size(); ++i) if (moved[i].luz.presente && moved[i].luz.encendida) { moved[i].luz.desplazamiento += glm::vec3(0.7f, 0.0f, 0.0f); movedIndex = i; break; }
		check(movedIndex < moved.size(), "found a lamp to move");
		BakedLightingController::Options noBake = options; noBake.allowBake = false;
		controller.Configure(noBake);
		controller.Update(moved);
		check(controller.GridValid(), "a moved lamp does not drop the grid");
		const std::vector<rendering::SceneLight> movedLit = BuildSceneLights(moved, true);
		const auto movedTable = controller.ChannelTable(movedLit);
		int onGrid = 0, exact = 0;
		for (std::size_t j = 0; j < movedLit.size(); ++j) (movedTable[kFirstSceneLightSlot + j] >= 0 ? onGrid : exact)++;
		// Lamps beyond the 16 baked channels (the blackboard lamp is the 17th) always use the exact path.
		const int beyondChannels = static_cast<int>(std::count_if(declared.begin(), declared.end(), [&](const rendering::SceneLight& lamp) {
			const auto index = static_cast<std::size_t>(&lamp - declared.data());
			if (index < static_cast<std::size_t>(kBakedLampChannels)) return false;
			return std::any_of(movedLit.begin(), movedLit.end(), [&](const rendering::SceneLight& l) { return l.id == lamp.id; }); }));
		check(exact == 1 + beyondChannels && onGrid == static_cast<int>(movedLit.size()) - 1 - beyondChannels,
			"exactly the moved lamp and the lamps beyond the baked channels take the exact path");
		// 4. a static occluder moved: the whole grid is dropped
		std::vector<SceneObject> shifted = objects;
		const std::uint64_t before = LightVisibilityOccluderKey(occluders);
		bool changed = false;
		for (SceneObject& object : shifted)
		{
			if (!object.fisica.presente || object.fisica.tipo != physics::BodyType::Static || object.luz.presente) continue;
			object.position += glm::vec3(1.0f, 0.0f, 0.0f);
			if (LightVisibilityOccluderKey(BuildOccluders(shifted)) != before) { changed = true; break; }
			object.position -= glm::vec3(1.0f, 0.0f, 0.0f);
		}
		check(changed, "found a static occluder whose movement changes the occluder key");
		controller.Update(shifted);
		check(!controller.GridValid() && controller.Generation() > generation, "moving a static occluder drops the whole grid");
		check(controller.ChannelTable(movedLit)[kFirstSceneLightSlot] == -1, "with no grid every slot is the exact path");
	}
	{	// 5. no shipped file, no cache, bake allowed: computed on a worker, cached, and a second run loads the cache
		BakedLightingController first;
		BakedLightingController::Options options;
		options.cacheDirectory = temp / "cache"; options.bakeThreads = 8;
		first.Configure(options);
		check(!first.GridValid(), "no grid before the first update");
		check(waitFor(first, objects, [&] { return first.GridValid(); }), "background bake finishes");
		check(first.GridSource() == BakedLightingController::Source::Baked && first.Grid() && first.Grid()->texels == reference.texels, "bake result equals the reference (any thread count)");
		BakedLightingController second;
		second.Configure(options);
		check(waitFor(second, objects, [&] { return second.GridValid(); }), "cached grid loads");
		check(second.GridSource() == BakedLightingController::Source::Cache, "second run comes from the disk cache");
		second.DiscardTexels();
		check(second.GridValid() && second.Grid()->texels[0].empty(), "CPU texels can be released after the GPU upload");
	}
	{	// 6. nothing available and baking forbidden: stays on the exact path and does not retry in a loop
		BakedLightingController controller;
		BakedLightingController::Options options;
		options.shippedDirectory = temp / "missing"; options.shippedKey = shippedKey; options.cacheDirectory = temp / "empty"; options.allowBake = false;
		controller.Configure(options);
		controller.Update(objects);
		check(!waitFor(controller, objects, [&] { return controller.GridValid(); }, 1.5), "no grid appears from nothing");
		check(!controller.Baking(), "a failed load is attempted once, not every update");
		BakedLightingController disabled;
		disabled.Disable();
		disabled.Update(objects);
		check(!disabled.GridValid() && !disabled.Baking() && disabled.Disabled(), "a disabled controller never builds");
	}
	std::filesystem::remove_all(temp);
	if (failures == 0) std::cout << "QuestBakedLightingTests: PASS\n";
	return failures;
}
