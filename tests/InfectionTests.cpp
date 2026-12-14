// HIRITY_CORRUPTION_V9: timeline, colours, reveal monotonicity, activity envelope, binary roots, shader sources.
#include "src/rendering/ServerActivity.h"
#include "src/gameplay/run/RunClock.h"
#include "src/rendering/InfectionData.h"
#include "src/rendering/InfectionShaders.h"
#include "src/rendering/InfectionTimeline.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace rendering::infection;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cerr << "FAIL: " << msg << '\n'; ++failures; } } while (0)

static std::string ReadText(const std::filesystem::path& p)
{
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss; ss << in.rdbuf();
	return ss.str();
}
static const std::filesystem::path Root() { return std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR); }

static void TestTimeline()
{
	CHECK(kSeed == 2307u, "generator seed 2307");
	CHECK(kTransitionStart == 120.0f && kTransitionEnd == 420.0f, "transition window 120..420 s");
	CHECK(ColourMix(0) == 0.0f && ColourMix(60) == 0.0f && ColourMix(120) == 0.0f, "green until 120 s");
	CHECK(ColourMix(420) == 1.0f && ColourMix(600) == 1.0f, "lilac from 420 s");
	CHECK(std::abs(ColourMix(270) - 0.5f) < 1e-5f, "smoothstep midpoint");
	float previous = -1.0f;
	for (int t = 0; t <= 600; ++t) { const float k = ColourMix(t); CHECK(k >= previous, "colour mix monotone"); previous = k; }
	CHECK(ColourMix(-5.0) == 0.0f && ColourMix(std::nan("")) == 0.0f && ColourMix(1e9) == 1.0f, "invalid and huge seconds are clamped");
	// spatial variation is moderate and bounded: neighbouring points never differ by more than the spread
	for (float s = 0.0f; s <= 1.0f; s += 0.1f)
		CHECK(std::abs(ColourMixLocal(270, s) - ColourMixLocal(270, 0.5f)) < 0.6f, "spatial variation is moderate");

	// Green dominates early, lilac late (sRGB references #34CE68 and #A45CF1).
	const Rgb early = Lerp(kGreenSrgb, kLilacSrgb, ColourMix(60)), late = Lerp(kGreenSrgb, kLilacSrgb, ColourMix(480));
	CHECK(early[1] > early[0] && early[1] > early[2], "early colour is green");
	CHECK(late[2] > late[1] && late[0] > late[1], "late colour is lilac");
	CHECK(std::abs(kGreenSrgb[0] - 0x34 / 255.0f) < 1e-3f && std::abs(kLilacSrgb[2] - 0xF1 / 255.0f) < 1e-3f &&
		std::abs(kBaseSrgb[0] - 0x17 / 255.0f) < 1e-3f, "reference colours from the brief");
	CHECK(SrgbToLinear(1.0f) == 1.0f && SrgbToLinear(0.0f) == 0.0f && SrgbToLinear(0.5f) < 0.25f, "sRGB to linear");
	const Rgb f0 = FixtureTint(0), f1 = FixtureTint(600);
	const Rgb hirity0 = HirityTint(0), hirityMid = HirityTint(270), hirity1 = HirityTint(600);
	const Rgb greenLinear = ToLinear(kGreenSrgb), lilacLinear = ToLinear(kLilacSrgb);
	CHECK(std::abs(hirity0[0] - greenLinear[0]) < 1e-6f && std::abs(hirity0[1] - greenLinear[1]) < 1e-6f &&
		std::abs(hirity0[2] - greenLinear[2]) < 1e-6f && std::abs(hirity1[0] - lilacLinear[0]) < 1e-6f &&
		std::abs(hirity1[1] - lilacLinear[1]) < 1e-6f && std::abs(hirity1[2] - lilacLinear[2]) < 1e-6f &&
		hirityMid[2] > hirity0[2] && hirityMid[0] > hirity0[0],
		"Hirity tint follows the shared green-to-lilac server timeline");
	CHECK(f0[1] == 1.0f && f0[1] > f0[0] && f0[1] > f0[2], "fixture starts green");
	CHECK(f1[2] == 1.0f && f1[0] > f1[1], "fixture ends lilac");
	for (int t = 0; t <= 600; t += 30) { const Rgb c = FixtureTint(t); CHECK(std::max({ c[0], c[1], c[2] }) == 1.0f, "fixture brightness preserved"); }

	// Reveal is monotone per branch: a branch that appeared never disappears.
	for (float appear : { 0.0f, 55.5f, 300.0f }) {
		float last = 0.0f;
		for (int t = 0; t <= 600; ++t) { const float r = RevealFactor(appear, t, kRevealSoftSeconds); CHECK(r + 1e-6f >= last, "reveal never decreases"); last = r; }
		CHECK(RevealFactor(appear, appear - 1.0, 7.0f) == 0.0f && RevealFactor(appear, appear + 30.0, 7.0f) == 1.0f, "reveal edges");
	}
	CHECK(ParsePreview("0") && *ParsePreview("0") == 0.0, "preview 0");
	for (const char* s : { "60", "120", "240", "420", "600" }) CHECK(ParsePreview(s) && *ParsePreview(s) == std::atof(s), "preview state");
	CHECK(*ParsePreview("9999") == 600.0, "preview clamps to 600");
	CHECK(!ParsePreview("abc") && !ParsePreview("-3") && !ParsePreview("") && !ParsePreview(nullptr) && !ParsePreview("12x"), "invalid preview ignored");
	PreviewOverride() = 240.0;
	CHECK(EffectiveSeconds(10.0) == 240.0, "script preview overrides the clock for rendering only");
	PreviewOverride() = -1.0;
	CHECK(EffectiveSeconds(10.0) == 10.0 || PreviewSeconds().has_value(), "no preview: the run clock is used");
}

static void TestRunClockContract()
{
	// The progression follows run::Clock: it does not advance while paused and restarts with a new run.
	game::run::Clock clock;
	clock.Start();
	clock.Advance(100.0, true);
	CHECK(clock.Elapsed() == 100.0, "advances while playing");
	clock.Advance(50.0, false);
	CHECK(clock.Elapsed() == 100.0, "pause freezes the progression");
	clock.Start();
	CHECK(clock.Elapsed() == 0.0 && ColourMix(clock.Elapsed()) == 0.0, "a new run restarts green and empty");
	CHECK(game::run::kTargetSeconds == kMaskSeconds, "mask time range equals the 10 minute run");
	clock.ApplyAuthority(321.5, true, false, game::run::Outcome::None);
	CHECK(clock.Elapsed() == 321.5 && clock.Running() && !clock.Finished(), "host snapshot replaces client clock without resetting run state");
	clock.ApplyAuthority(600.0, false, true, game::run::Outcome::TimeExpired);
	CHECK(clock.Elapsed() == 600.0 && !clock.Running() && clock.Finished() && clock.Result() == game::run::Outcome::TimeExpired,
		"host terminal clock snapshot applies the shared outcome");
}

static void TestActivity()
{
	ActivityEnvelope a;
	CHECK(a.Value() == 0.0f, "rest: zero");
	for (int i = 0; i < 100; ++i) a.Update(0.05f, true, 0);
	CHECK(std::abs(a.Value() - ActivityEnvelope::kSpeakingLevel) < 1e-3f, "speaking: moderate level");
	a.Update(0.05f, true, 1);
	CHECK(a.Anomaly() == 1.0f && a.Value() == 1.0f, "anomaly event: brief alteration");
	for (int i = 0; i < 200; ++i) a.Update(0.05f, false, 0);
	CHECK(a.Value() == 0.0f, "reaction fades out smoothly");
	float v = 1.0f; ActivityEnvelope b; b.Update(0.05f, false, 1);
	for (int i = 0; i < 100; ++i) { b.Update(0.05f, false, 0); CHECK(b.Value() <= v + 1e-6f, "fade is monotone"); v = b.Value(); }
	b.Update(std::nan(""), true, 0);
	CHECK(b.Value() >= 0.0f && b.Value() <= 1.0f, "non-finite delta ignored");
	SetActivity(7.0f); CHECK(Activity() == 1.0f, "activity clamped"); SetActivity(0.0f);
}

static bool IsRackListed();
static void TestLayoutAndShaders()
{
	const std::string frag = ReadText(Root() / "assets/shaders/phong_shdrML.frag");
	CHECK(!frag.empty(), "phong fragment shader readable");
	const std::string defineRegions = "#define INF_REGIONS " + std::to_string(kRegionCount);
	CHECK(frag.find(defineRegions) != std::string::npos, "shader INF_REGIONS matches the generated layout");
	CHECK(frag.find("HIRITY_CORRUPTION_V9") != std::string::npos, "V9 present");
	CHECK(frag.find("serverVein") == std::string::npos && frag.find("uServerCorruptionTime") == std::string::npos && frag.find("HIRITY_CORRUPTION_V8") == std::string::npos,
		"old V8 segments are gone (never two infections at once)");
	const std::string questSrc = ReadText(Root() / "src/platform/android/QuestShaderSources.h");
	CHECK(questSrc.find("serverVein") == std::string::npos && questSrc.find("uServerCorruptionTime") == std::string::npos, "Quest native shader has no V8");
	CHECK(questSrc.find(defineRegions) != std::string::npos, "Quest native shader region count matches");
	{
		// The effect text (uniforms + infectionLocate/infectionApply) is shared verbatim between both shaders.
		const auto block = [](const std::string& text) {
			const auto from = text.find("// HIRITY_CORRUPTION_V9");
			const auto to = text.find("void main", from);
			std::string out = from == std::string::npos || to == std::string::npos ? std::string() : text.substr(from, to - from);
			out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
			while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
			return out;
		};
		const std::string d = block(frag), q = block(questSrc);
		CHECK(!d.empty() && d == q, "Quest native shader uses the same V9 effect text as desktop");
		CHECK(questSrc.find("if (uInfectionTime > 0.0)") != std::string::npos && questSrc.find("infectionApply(gamma") != std::string::npos,
			"Quest applies V9 in gamma space only on receivers");
	}

	// Uniform restoration: the renderer resets everything it sets per object.
	const std::string renderer = ReadText(Root() / "src/rendering/LegacyVgiSceneRenderer.cpp");
	CHECK(renderer.find("SetObjectActive(ctx.shader_programID, false)") != std::string::npos, "infection flag restored after each object");
	CHECK(renderer.find("\"uLampEmissionTintDelta\"), 0.0f, 0.0f, 0.0f") != std::string::npos, "fixture tint restored after each object");

	CHECK(kReceiverCount >= 14 && IsRackListed(), "receiver list");
	// No per-branch dynamic lights anywhere in the new code.
	for (const char* f : { "src/rendering/InfectionRenderer.cpp", "src/rendering/InfectionShaders.h" })
		CHECK(ReadText(Root() / f).find("LightSource") == std::string::npos, "no light sources in infection code");
}

static bool IsRackListed()
{
	// Every rack of the scene list receives the infection, each exactly once.
	for (const auto rack : rendering::server_activity::RackIds) {
		int found = 0;
		for (int i = 0; i < kReceiverCount; ++i) if (kReceivers[i] == rack) ++found;
		if (found != 1) return false;
	}
	return true;
}

static void TestRootsFile()
{
	RootsData d; std::string error;
	CHECK(LoadRoots(Root() / kRootsFile, d, error), "roots file parses: " + error);
	if (d.vertices.empty()) return;
	CHECK(d.Triangles() > 1000 && d.Triangles() <= 10000, "triangle budget (<= 10000)");
	CHECK(d.sectors.size() >= 2 && d.sectors.size() <= 4, "grouped in a few sectors (few draw calls)");
	std::size_t covered = 0;
	for (const auto& s : d.sectors) covered += s.indexCount;
	CHECK(covered == d.indices.size(), "sectors cover every index exactly once");
	float maxRadius = 0.0f, maxAppear = 0.0f;
	for (const auto& v : d.vertices) {
		CHECK(std::isfinite(v.center[0]) && std::isfinite(v.radius) && std::isfinite(v.appear), "finite vertex");
		maxRadius = std::max(maxRadius, v.radius); maxAppear = std::max(maxAppear, v.appear);
		CHECK(v.center[0] > 0.6f && v.center[0] < 7.9f && v.center[1] > -7.0f && v.center[1] < -3.6f && v.center[2] > -3.2f && v.center[2] < 0.0f,
			"root vertex inside the server room shell");
		const bool doorway = std::abs(v.center[0] - 5.2f) < 0.6f && v.center[1] > -3.95f && v.center[2] < -0.95f;
		CHECK(!doorway, "no root crosses the doorway");
	}
	CHECK(maxRadius < 0.045f && maxRadius > 0.02f, "principal roots are 3-6 cm in diameter");
	CHECK(maxAppear <= kGrowthEndSeconds + 1.0f, "every root appears before the end of the growth window");
	// Branches in the ceiling, walls and around the racks.
	bool ceiling = false, wall = false, rack = false;
	for (const auto& v : d.vertices) {
		ceiling |= v.center[2] > -0.3f;
		wall |= (v.center[1] < -6.75f || v.center[0] < 0.95f || v.center[0] > 7.55f) && v.center[2] < -0.5f;
		rack |= v.center[1] > -5.8f && v.center[1] < -5.5f && v.center[2] < -1.0f;
	}
	CHECK(ceiling && wall && rack, "roots exist on the ceiling, the walls and the racks");
	std::vector<char> bad = { 'H','I','N','8' };
	RootsData tmp; CHECK(!ParseRoots(bad, tmp, error), "bad magic rejected");
}

static GLuint Compile(GLenum type, const std::string& src, std::string& log)
{
	const GLuint s = glCreateShader(type);
	const char* p = src.c_str();
	glShaderSource(s, 1, &p, nullptr); glCompileShader(s);
	GLint ok = GL_FALSE; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (ok != GL_TRUE) { char buf[2048]{}; glGetShaderInfoLog(s, sizeof(buf), nullptr, buf); log = buf; glDeleteShader(s); return 0; }
	return s;
}

static int TestGl()
{
	if (glfwInit() != GLFW_TRUE) { std::cout << "SKIP GL part: no graphics environment\n"; return 0; }
	glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	GLFWwindow* w = glfwCreateWindow(64, 64, "InfectionTests", nullptr, nullptr);
	if (!w) { glfwTerminate(); std::cout << "SKIP GL part: no hidden context\n"; return 0; }
	glfwMakeContextCurrent(w);
	glewExperimental = GL_TRUE;
	if (glewInit() != GLEW_OK) { glfwDestroyWindow(w); glfwTerminate(); std::cout << "SKIP GL part: GLEW\n"; return 0; }
	glGetError();
	std::string log;
	// Desktop Phong: compile, link and find the new uniforms (they must not be optimised away).
	const std::string vs = ReadText(Root() / "assets/shaders/phong_shdrML.vert"), fs = ReadText(Root() / "assets/shaders/phong_shdrML.frag");
	const GLuint v = Compile(GL_VERTEX_SHADER, vs, log); CHECK(v != 0, "phong vertex compiles: " + log);
	log.clear();
	const GLuint f = Compile(GL_FRAGMENT_SHADER, fs, log); CHECK(f != 0, "phong fragment (V9) compiles: " + log);
	if (v && f) {
		const GLuint prog = glCreateProgram(); glAttachShader(prog, v); glAttachShader(prog, f); glLinkProgram(prog);
		GLint ok = GL_FALSE; glGetProgramiv(prog, GL_LINK_STATUS, &ok); CHECK(ok == GL_TRUE, "phong program links");
		for (const char* u : { "uInfectionTime", "uInfectionActivity", "uInfectionMask", "uInfRegA", "uInfRegB", "uInfRegC", "uInfectionGreen",
				"uInfectionLilac", "uInfectionBase", "uInfectionParams", "uLampEmissionTintDelta" })
			CHECK(glGetUniformLocation(prog, u) >= 0, std::string("uniform alive: ") + u);
		glDeleteProgram(prog);
	}
	// Roots program (the exact strings the renderer uses).
	log.clear();
	const GLuint rv = Compile(GL_VERTEX_SHADER, kRootsVertexGl, log); CHECK(rv != 0, "roots vertex compiles: " + log);
	log.clear();
	const GLuint rf = Compile(GL_FRAGMENT_SHADER, kRootsFragmentGl, log); CHECK(rf != 0, "roots fragment compiles: " + log);
	if (rv && rf) {
		const GLuint prog = glCreateProgram(); glAttachShader(prog, rv); glAttachShader(prog, rf); glLinkProgram(prog);
		GLint ok = GL_FALSE; glGetProgramiv(prog, GL_LINK_STATUS, &ok); CHECK(ok == GL_TRUE, "roots program links");
		glDeleteProgram(prog);
	}
	// The GLES flavour is only attempted: a desktop driver may refuse "#version 300 es"; that is a note, not a failure.
	log.clear();
	const GLuint ev = Compile(GL_VERTEX_SHADER, EsVariant(kRootsVertexGl, false), log);
	if (!ev) std::cout << "NOTE: this desktop driver does not accept #version 300 es (" << log.substr(0, 80) << "); the GLES text is NOT validated here.\n";
	else {
		const GLuint ef = Compile(GL_FRAGMENT_SHADER, EsVariant(kRootsFragmentGl, true), log);
		CHECK(ef != 0, "GLES roots fragment compiles: " + log);
	}
	glfwDestroyWindow(w); glfwTerminate();
	return 0;
}

int main()
{
	TestTimeline();
	TestRunClockContract();
	TestActivity();
	TestLayoutAndShaders();
	TestRootsFile();
	TestGl();
	if (failures == 0) std::cout << "InfectionTests OK\n";
	return failures == 0 ? 0 : 1;
}
