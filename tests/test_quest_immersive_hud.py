#!/usr/bin/env python3
"""Source contract of the Quest immersive interface: nothing persistent follows the eyes while playing.

QuestEntry.cpp only builds for Android, so this is the check the desktop test run can make.
"""
import pathlib
import re
import unittest

SOURCE = (pathlib.Path(__file__).resolve().parents[1] / "src/platform/android/QuestEntry.cpp").read_text(encoding="utf-8")


def body(name: str) -> str:
    start = SOURCE.index(f"void {name}(")
    return SOURCE[start:SOURCE.index("\n\t}\n", start)]


class ImmersiveHud(unittest.TestCase):
    def test_hud_never_repeats_clock_mission_or_sanity(self):
        hud = body("UpdateHud")
        for banned in ("HudText(", "CurrentMission(", "sanity_", "CORDURA", "watchAlertSeconds_", "Has despertado"):
            self.assertNotIn(banned, hud)

    def test_generic_aiming_prompts_end_with_the_tutorial(self):
        hud = body("UpdateHud")
        for action in ("Open", "Close"):
            self.assertIn(f"!tutorialDone_ && hintTarget_.accion == gi::InteractionAction::{action})", hud)
        self.assertRegex(hud, r'else if \(!tutorialDone_\)\s+lines\.push_back\(\{"Grip: agarrar"')

    def test_last_tutorial_line_expires(self):
        self.assertIn("tutorialFinalLineSeconds_ < 8.0f", body("UpdateHud"))

    def test_no_head_locked_mission_plaque(self):
        self.assertNotIn("CanvasLayer::Plaque", SOURCE)

    def test_subtitles_are_off_unless_chosen(self):
        self.assertRegex(SOURCE, r"bool subtitlesOn_\{false\}, captionsOn_\{false\};")
        self.assertIn("ResolveTextPrefs(", SOURCE)
        self.assertRegex(SOURCE, re.compile(r"if \(subtitlesOn_ && runClock_\.Result\(\).*kDefeatVoiceAt"))

    def test_watch_pose_is_never_cached(self):
        devices = body("BuildWristDevices")
        self.assertIn("showWatch = WristAnchor(0,pose,anchor) &&", devices)
        self.assertNotIn("static ", devices)


if __name__ == "__main__":
    unittest.main()
