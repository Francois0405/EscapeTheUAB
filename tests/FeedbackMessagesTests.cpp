#include "src/gameplay/interaction/FeedbackMessages.h"
#include "src/gameplay/interaction/InventoryPanelRules.h"
#include "src/ui/InventoryLayout.h"
#include "src/ui/UiScale.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>

namespace
{
	int failures = 0;

	void Check(bool condition, const char* what)
	{
		if (condition) return;
		std::cerr << "FAIL: " << what << '\n';
		++failures;
	}

	bool Near(float a, float b, float eps = 1.0e-4f) { return std::fabs(a - b) <= eps; }

	using namespace game::feedback;
	namespace inv = game::inventory;

	void Typewriter()
	{
		const Timing timing{10.0f, 1.0f, 0.5f};
		Check(VisibleText("Hola", 0.0f, timing).empty(), "nothing is written at age 0");
		Check(VisibleText("Hola", -1.0f, timing).empty(), "a negative age writes nothing");
		Check(VisibleText("Hola", 0.15f, timing) == "H", "one letter after 0.15 s at 10 chars/s");
		Check(VisibleText("Hola", 0.35f, timing) == "Hol", "three letters after 0.35 s");
		Check(VisibleText("Hola", 0.4f, timing) == "Hola", "all letters once 4/10 s have passed");
		Check(VisibleText("Hola", 100.0f, timing) == "Hola", "never longer than the text");
		Check(VisibleText("", 1.0f, timing).empty(), "empty text stays empty");
		Check(VisibleText("Hola", 1.0f, Timing{0.0f, 1.0f, 0.5f}) == "Hola", "zero speed shows everything at once");
		// UTF-8: 'ñ' and 'é' take two bytes; the cut never splits one.
		const std::string spanish = "Mantén año";
		Check(CodepointCount(spanish) == 10, "code points are counted, not bytes");
		Check(VisibleText(spanish, 0.55f, timing) == std::string("Mant\xC3\xA9"), "five code points end after the accent");
		Check(VisibleText(spanish, 0.45f, timing) == std::string("Mant"), "four code points stop before the accent");
	}

	void Opacity_()
	{
		const Timing timing{10.0f, 1.0f, 0.5f};
		const std::size_t n = 10;   // typing takes 1 s, hold 1 s, fade 0.5 s
		Check(Near(Opacity(n, 0.0f, timing), 1.0f), "opaque at the start");
		Check(Near(Opacity(n, 1.9f, timing), 1.0f), "opaque while typing and holding");
		Check(Near(Opacity(n, 2.25f, timing), 0.5f), "half faded after 0.25 s of fade");
		Check(Near(Opacity(n, 2.5f, timing), 0.0f), "transparent at the end");
		Check(Near(Opacity(n, 9.0f, timing), 0.0f), "stays transparent");
		Check(Near(LifetimeSeconds(n, timing), 2.5f), "lifetime = typing + hold + fade");
	}

	void Board()
	{
		MessageBoard board;
		Check(board.Empty(), "a new board is empty");
		board.ShowWorld("Desbloqueado", Tone::Unlocked, glm::vec3(1.0f, 2.0f, 3.0f));
		Check(!board.World(), "no letter is visible at age 0");
		board.Advance(0.2f);
		const auto world = board.World();
		Check(world && !world->text.empty() && world->text.size() < world->full.size(), "the text is written progressively");
		Check(world && world->full == "Desbloqueado", "the full text is kept for anchoring");
		Check(world && world->tone == Tone::Unlocked && Near(world->anchor.z, 3.0f), "tone and anchor are kept");
		board.Advance(10.0f);
		Check(!board.World() && board.Empty(), "the message disappears after its lifetime");

		// The same message that is still being written is not restarted by repeated key presses.
		board.ShowCorner(kMissingKeyText, Tone::Denied);
		board.Advance(0.3f);
		const std::size_t before = board.Corner() ? board.Corner()->text.size() : 0;
		board.ShowCorner(kMissingKeyText, Tone::Denied);
		board.Advance(0.0f);
		Check((board.Corner() ? board.Corner()->text.size() : 0) == before, "repeating a message mid-typing does not restart it");
		// Once it has finished writing, repeating it starts it over.
		board.Advance(1.5f);
		board.ShowCorner(kMissingKeyText, Tone::Denied);
		Check(!board.Corner(), "repeating a finished message starts the typewriter again");
		// A different message replaces the previous one.
		board.ShowCorner(kKeyCollectedText, Tone::Info);
		board.Advance(0.1f);
		Check(board.Corner() && board.Corner()->full == kKeyCollectedText, "a new message replaces the old one in its slot");

		board.Advance(-1.0f);
		board.Advance(std::nanf(""));
		board.Clear();
		Check(board.Empty(), "Clear removes every message");
	}

	void Events()
	{
		MessageBoard board;
		const glm::vec3 door(4.0f, 5.0f, 1.0f);
		board.Announce({inv::EventType::DoorDenied, door});
		board.Advance(5.0f);
		Check(board.Empty(), "messages expire");
		board.Announce({inv::EventType::DoorDenied, door});
		board.Advance(1.5f);   // long enough to type everything, short enough to still be held
		Check(board.World() && board.World()->full == kDeniedText && board.World()->tone == Tone::Denied,
			"a denied door shows the red message next to the door");
		Check(board.World() && Near(board.World()->anchor.x, 4.0f) && Near(board.World()->anchor.z, 1.0f),
			"without a ray hit the label falls back to the door's interaction point");
		board.Clear();
		const glm::vec3 hit(3.5f, 4.7f, 0.4f);
		board.Announce({inv::EventType::DoorDenied, door}, &hit);
		board.Advance(1.5f);
		Check(board.World() && Near(board.World()->anchor.x, 3.5f) && Near(board.World()->anchor.z, 0.4f),
			"the label is anchored to the point the ray hit on the leaf");
		board.Clear();
		board.Announce({inv::EventType::DoorDenied, door});
		board.Advance(1.5f);
		Check(board.Corner() && board.Corner()->full == kMissingKeyText, "a denied door also shows 'Falta 1 llave'");

		board.Clear();
		board.Announce({inv::EventType::DoorUnlocked, door});
		board.Advance(1.2f);
		Check(board.World() && board.World()->full == kUnlockedText && board.World()->tone == Tone::Unlocked,
			"unlocking shows the green message");
		Check(!board.Corner(), "unlocking adds no corner message");

		board.Clear();
		board.Announce({inv::EventType::KeyCollected, door});
		board.Advance(1.2f);
		Check(board.Corner() && board.Corner()->full == kKeyCollectedText, "picking up the key shows 'Llave 1 recogida'");
		Check(!board.World(), "picking up the key adds no floating label");
		Check(std::string(kDeniedText) == "No puedo abrirla" && std::string(kMissingKeyText) == "Falta 1 llave" &&
			std::string(kUnlockedText) == "Desbloqueado" && std::string(kKeyCollectedText) == "Llave 1 recogida",
			"the texts are the ones the player asked for");
	}

	void PanelRules()
	{
		using namespace game::interaction;
		PanelSituation ok;
		ok.playing = ok.inputActive = true;
		Check(CanOpenInventoryPanel(ok), "Tab opens in local desktop play");
		for (int i = 0; i < 5; ++i)
		{
			PanelSituation blocked = ok;
			bool* flags[] = {&blocked.editor, &blocked.xrSession, &blocked.stereoPreview,
				&blocked.introCinematic, &blocked.textInput};
			*flags[i] = true;
			Check(!CanOpenInventoryPanel(blocked), "editor, VR, stereo, intro and text input block opening");
		}
		PanelSituation lan = ok;
		lan.online = true;
		Check(CanOpenInventoryPanel(lan), "LAN play may open the panel: the inventory mirrors the host");
		Check(!MustCloseInventoryPanel(lan), "an open panel stays open in LAN play");
		PanelSituation menu = ok;
		menu.playing = false;
		Check(!CanOpenInventoryPanel(menu), "no panel in menu, pause or result");
		PanelSituation unfocused = ok;
		unfocused.inputActive = false;
		Check(!CanOpenInventoryPanel(unfocused), "no panel without active game input");
		Check(!MustCloseInventoryPanel(ok), "an open panel stays open in local play");
		PanelSituation unfocusedOpen = ok;
		unfocusedOpen.inputActive = false;
		Check(!MustCloseInventoryPanel(unfocusedOpen), "losing focus does not close the panel");
		for (int i = 0; i < 3; ++i)
		{
			PanelSituation leave = ok;
			bool* flags[] = {&leave.editor, &leave.xrSession, &leave.stereoPreview};
			*flags[i] = true;
			Check(MustCloseInventoryPanel(leave), "the panel closes in the editor, VR or stereo preview");
		}
		PanelSituation result = ok;
		result.playing = false;
		Check(MustCloseInventoryPanel(result), "the panel closes when the game leaves PLAYING");
		Check(std::string(InventoryItemName(game::puzzle::kKeyId)) == "Llave 1", "the key is called Llave 1");
		Check(InventoryItemName("obj_cubo") == nullptr, "unknown ids have no inventory name");
	}

	struct Camera { glm::vec3 eye; glm::vec3 forward; float aspect; };

	glm::vec4 ClipOf(const Camera& camera, const glm::vec3& point)
	{
		const glm::mat4 projection = glm::perspective(glm::radians(60.0f), camera.aspect, 0.1f, 100.0f);
		const glm::mat4 view = glm::lookAt(camera.eye, camera.eye + camera.forward, glm::vec3(0.0f, 0.0f, 1.0f));
		return projection * view * glm::vec4(point, 1.0f);
	}

	glm::vec3 Direction(float yawDeg, float pitchDeg)
	{
		const float yaw = glm::radians(yawDeg), pitch = glm::radians(pitchDeg);
		return glm::vec3(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
	}

	// The label is anchored to the point where the gaze ray hit the leaf, which lies on the ray and therefore in
	// front of the camera, whatever the door's centre is doing. Sweep eye heights, distances from 10 cm to 2 m,
	// yaw, pitch, a small mismatch between camera and gaze (shake, bob) and three aspect ratios.
	void LabelAnchor_()
	{
		// The audit's first case: 32 cm from the door plane, 38 cm from its centre, centre anchor off screen.
		{
			const Camera camera{glm::vec3(0.0f, 0.0f, 1.6f), glm::vec3(0.0f, 1.0f, 0.0f), 1280.0f / 720.0f};
			const glm::vec4 clip = ClipOf(camera, glm::vec3(0.38f, 0.32f, 1.6f));
			Check(std::fabs(clip.x / clip.w) > 1.1f, "the centre of a close door really is off screen");
			const LabelAnchor centre = ProjectLabelAnchor(clip.x, clip.y, clip.z, clip.w);
			Check(centre.valid && centre.clamped && centre.x > 0.5f, "the off-screen centre is kept inside the safe area");
		}
		// The audit's second case: crouched, 32 cm away, aiming at the low part of the leaf. The raised centre is
		// behind the camera plane (w < 0) but the hit point is not.
		{
			const glm::vec3 forward = Direction(90.0f, -50.0f);
			const Camera camera{glm::vec3(0.0f, 0.0f, 0.55f), forward, 1280.0f / 720.0f};
			const glm::vec3 hit = camera.eye + forward * 0.32f;
			const glm::vec3 raisedCentre(0.0f, 0.32f, 1.9f);
			const glm::vec4 centreClip = ClipOf(camera, raisedCentre);
			Check(centreClip.w < 0.0f, "the raised door centre is behind the camera plane in this case");
			Check(!ProjectLabelAnchor(centreClip.x, centreClip.y, centreClip.z, centreClip.w).valid,
				"a centre anchor would have dropped the label");
			const glm::vec4 hitClip = ClipOf(camera, hit);
			const LabelAnchor anchor = ProjectLabelAnchor(hitClip.x, hitClip.y, hitClip.z, hitClip.w);
			Check(anchor.valid, "the hit point keeps the label visible");
		}

		int cases = 0, failing = 0;
		const float aspects[] = {4.0f / 3.0f, 16.0f / 9.0f, 21.0f / 9.0f};
		const float heights[] = {0.35f, 0.7f, 1.0f, 1.4f, 1.6f, 1.8f};
		const float distances[] = {0.10f, 0.20f, 0.32f, 0.50f, 0.70f, 1.0f, 1.5f, 2.0f};
		const float mismatch[] = {-5.0f, 0.0f, 5.0f};
		for (float aspect : aspects)
			for (float height : heights)
				for (float distance : distances)
					for (float yaw = 0.0f; yaw < 360.0f; yaw += 45.0f)
						for (float pitch = -80.0f; pitch <= 80.0f; pitch += 20.0f)
							for (float dyaw : mismatch)
								for (float dpitch : mismatch)
								{
									const glm::vec3 gaze = Direction(yaw, pitch);
									const Camera camera{glm::vec3(1.0f, -2.0f, height), Direction(yaw + dyaw, pitch + dpitch * 0.5f), aspect};
									const glm::vec3 hit = camera.eye + gaze * distance;
									const glm::vec4 clip = ClipOf(camera, hit);
									const LabelAnchor anchor = ProjectLabelAnchor(clip.x, clip.y, clip.z, clip.w);
									++cases;
									if (!anchor.valid || anchor.x < 0.1f || anchor.x > 0.9f || anchor.y < 0.1f || anchor.y > 0.9f)
										++failing;
								}
		Check(cases > 20000, "the sweep is large");
		if (failing) std::cerr << failing << " of " << cases << " sweep cases lost the label\n";
		Check(failing == 0, "the label is visible and inside the screen for every hit point of the sweep");

		const LabelAnchor inside = ProjectLabelAnchor(0.0f, 0.0f, 0.5f, 1.0f, 0.12f, 0.14f, 0.0f);
		Check(inside.valid && !inside.clamped && Near(inside.x, 0.5f) && Near(inside.y, 0.5f), "a centred anchor is untouched");
		const LabelAnchor lifted = ProjectLabelAnchor(0.0f, 0.0f, 0.5f, 1.0f);
		Check(lifted.valid && Near(lifted.y, 0.5f - kLabelLift), "the lift is applied on screen, above the anchor");
		Check(!ProjectLabelAnchor(0.0f, 0.0f, 0.0f, -1.0f).valid, "behind the camera there is no label");
		Check(!ProjectLabelAnchor(std::nanf(""), 0.0f, 0.0f, 1.0f).valid, "non finite input is rejected");
	}

	// Property: whatever the window, UI scale and content, the panels never overlap and are never cut by the screen.
	void Layout()
	{
		using namespace runtimeui;
		static_assert(kMinSupportedWidth == 480.0f && kMinSupportedHeight == 320.0f, "documented minimum window");
		const float widths[] = {160, 240, 320, 480, 640, 800, 960, 1024, 1280, 1920, 2560, 3840};
		const float heights[] = {120, 180, 240, 360, 480, 600, 720, 900, 1080, 1440, 2160};
		const float requested[] = {0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f};
		long cases = 0, supported = 0;
		int modes[4] = {0, 0, 0, 0};
		for (float w : widths)
			for (float h : heights)
				for (float requestedScale : requested)
					for (int fitted = 0; fitted < 2; ++fitted)
						for (int objectives = 0; objectives <= 12; ++objectives)
							for (int warnings : {0, 1, 3, 12})
							{
								// `fitted`: the scale the game really uses (FitUiScale) vs. the raw manual value.
								const float ui = fitted ? uiscale::FitUiScale(requestedScale, w, h, 540.0f, 550.0f) : requestedScale;
								if (ui <= 0.0f) continue;
								const QuestSheetCounts counts{std::max(0, objectives - 2), std::min(objectives, 2), warnings};
								const TabLayout l = ComputeTabLayout(w, h, ui, counts, 13.0f * ui);
								++cases;
								++modes[static_cast<int>(l.mode)];
								const std::string where = std::to_string(static_cast<int>(w)) + "x" + std::to_string(static_cast<int>(h)) +
									" ui=" + std::to_string(ui) + " obj=" + std::to_string(objectives) + " warn=" + std::to_string(warnings) + (fitted ? " fitted" : " raw");
								// Whatever the window (also below the supported minimum): both sections stay reachable, and the
								// page hint and the inventory page are never cut by the screen. Only Exclusive may be unclipped=false.
								Check(l.mode == TabMode::Exclusive || l.fits, ("only the exclusive pages may report fits = false: " + where).c_str());
								if (l.mode == TabMode::Exclusive)
								{
									Check(InsideScreen(l.hint, w, h), ("the page hint is never cut by the screen: " + where).c_str());
									Check(InsideScreen(l.inventory.rect, w, h) && l.inventory.slot > 0.0f,
										("the inventory page is reachable and on screen: " + where).c_str());
									Check(l.sheetScale >= kSheetScaleMin - 1.0e-4f, ("the sheet page scale stays valid: " + where).c_str());
								}
								// A layout that declares itself unsupported is only allowed for windows no game would use.
								// Only the scale the game really uses (capped to the window by FitUiScale) is promised a layout.
								const bool realistic = objectives <= 6 && warnings <= 3 && fitted == 1;
								if (!l.fits)
								{
									Check(w < kMinSupportedWidth || h < kMinSupportedHeight || !realistic,
										("a realistic window must always get a layout: " + where).c_str());
									continue;
								}
								++supported;
								Check(l.inventory.valid && l.inventory.slot >= 26.0f, ("the slots stay usable: " + where).c_str());
								Check(l.sheetScale >= 0.5f && l.sheetScale <= QuestSheetScale(ui, w, h) + 1.0e-4f,
									("the sheet is never larger than before: " + where).c_str());
								if (l.mode == TabMode::Exclusive)
								{
									Check(InsideScreen(l.inventory.rect, w, h), ("the inventory page is on screen: " + where).c_str());
									Check(InsideScreen(l.hint, w, h) && !Overlaps(l.hint, l.sheet),
										("the page hint is on screen and clear of the sheet: " + where).c_str());
								}
								else
								{
									Check(InsideScreen(l.inventory.rect, w, h), ("the inventory is on screen: " + where).c_str());
									Check(!Overlaps(l.inventory.rect, l.sheet), ("the inventory never covers the sheet: " + where).c_str());
								}
								// Nothing is cut by the screen when the content can be fitted at all (it always can for the
								// content the game produces; 12 warnings are beyond QuestPanel's own limits).
								if (realistic)
								{
									Check(l.sheet.x >= -0.01f && l.sheet.Bottom() <= h + 0.01f, ("the sheet is on screen: " + where).c_str());
									Check(QuestSheetContentHeight(l.sheetCounts, 13.0f * ui, l.sheetScale) <= l.sheet.h + 0.01f,
										("the sheet content is not clipped: " + where).c_str());
									// Inside the supported window nothing is ever left out.
									if (w >= kMinSupportedWidth && h >= kMinSupportedHeight)
										Check(l.sheetCounts.pending == counts.pending && l.sheetCounts.completed == counts.completed &&
											l.sheetCounts.warnings == counts.warnings, ("no row is left out in a supported window: " + where).c_str());
								}
							}
		std::cout << "layout sweep: " << cases << " cases, " << supported << " with a layout (side " << modes[0]
			<< ", stacked " << modes[1] << ", compact " << modes[2] << ", exclusive " << modes[3] << ")\n";
		Check(cases > 50000 && modes[0] > 0 && modes[1] > 0 && modes[2] > 0 && modes[3] > 0, "the sweep exercises every layout mode");

		Check(!ComputeTabLayout(0.0f, 0.0f, 1.0f, {}, 13.0f).inventory.valid, "an empty viewport has no layout");
		Check(Overlaps(Rect{0, 0, 10, 10}, Rect{5, 5, 10, 10}) && !Overlaps(Rect{0, 0, 10, 10}, Rect{10, 0, 10, 10}),
			"Overlaps detects intersection and allows touching edges");

		const QuestSheetCounts small{1, 1, 0}, busy{3, 2, 3};
		const TabLayout hd = ComputeTabLayout(1280.0f, 720.0f, 1.0f, small, 13.0f);
		Check(hd.mode == TabMode::Side && Near(hd.inventory.slot, 64.0f) && Near(hd.sheetScale, 1.0f), "720p keeps the grid beside the sheet at full size");
		const float u = uiscale::FitUiScale(1.25f, 800.0f, 720.0f, 540.0f, 550.0f);
		const TabLayout narrow = ComputeTabLayout(800.0f, 720.0f, u, busy, 13.0f * u);
		Check(narrow.mode != TabMode::Side && narrow.sheetScale < QuestSheetScale(u, 800.0f, 720.0f), "a narrow window stacks the grid under a smaller sheet");
		// The audit's second case: 640x360 logical (1280x720 physical at 2x), five completed objectives, two warnings.
		const float low = uiscale::FitUiScale(1.4f, 640.0f, 360.0f, 540.0f, 550.0f);
		const TabLayout shortWindow = ComputeTabLayout(640.0f, 360.0f, low, {0, 5, 2}, 13.0f * low);
		Check(shortWindow.fits, "the audit's low window gets a layout");
		Check(shortWindow.mode == TabMode::Exclusive || !Overlaps(shortWindow.inventory.rect, shortWindow.sheet),
			"the audit's low window never overlaps the panels");
		// The audit's third case: 640x240 logical, five completed objectives and three warnings. The sheet needs
		// more than the window offers at the usual scale, so it is shrunk (down to QuestPanel's minimum) and both
		// pages stay reachable with I; nothing is clipped and the hint is on screen.
		for (float requestedScale : {0.75f, 1.0f, 1.4f})
		{
			const float ui240 = uiscale::FitUiScale(requestedScale, 640.0f, 240.0f, 540.0f, 550.0f);
			const QuestSheetCounts auditCounts{0, 5, 3};
			const TabLayout flat = ComputeTabLayout(640.0f, 240.0f, ui240, auditCounts, 13.0f * ui240);
			Check(flat.mode == TabMode::Exclusive, "640x240 uses the two-page layout");
			Check(flat.fits, "640x240 with 5 completed objectives and 3 warnings is not clipped any more");
			Check(InsideScreen(flat.hint, 640.0f, 240.0f) && InsideScreen(flat.inventory.rect, 640.0f, 240.0f) &&
				flat.sheet.Bottom() <= 240.0f && flat.sheetScale >= kSheetScaleMin - 1.0e-4f,
				"640x240: sheet page, hint and inventory page are all on screen");
			Check(QuestSheetContentHeight(flat.sheetCounts, 13.0f * ui240, flat.sheetScale) <= flat.sheet.h + 0.01f,
				"640x240: the sheet content is not cut");
			Check(flat.sheetCounts.warnings == auditCounts.warnings && flat.sheetCounts.completed < auditCounts.completed,
				"640x240: the oldest rows (completed) are the ones left out, never the warnings");
		}
		// Below the minimum there may be clipping (QuestPanel cannot go under scale 0.5) but never an unreachable page.
		const TabLayout tiny = ComputeTabLayout(300.0f, 150.0f, 0.5f, {2, 3, 3}, 6.5f);
		Check(tiny.mode == TabMode::Exclusive && InsideScreen(tiny.hint, 300.0f, 150.0f) &&
			InsideScreen(tiny.inventory.rect, 300.0f, 150.0f) && tiny.inventory.slot > 0.0f,
			"a window below the supported minimum still reaches both pages with an uncut hint");
		const TabLayout uhd = ComputeTabLayout(3840.0f, 2160.0f, 1.75f, busy, 13.0f * 1.75f);
		Check(uhd.inventory.slot > hd.inventory.slot, "slots grow with the UI scale at 4K");
	}
}

int main()
{
	Typewriter();
	Opacity_();
	Board();
	Events();
	PanelRules();
	LabelAnchor_();
	Layout();
	if (failures == 0) std::cout << "Feedback message tests passed.\n";
	return failures == 0 ? 0 : 1;
}
