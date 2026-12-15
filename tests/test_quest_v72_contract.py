#!/usr/bin/env python3
"""V7.2 source/data contract for the Quest client and the shared scene.

QuestEntry.cpp and QuestSceneRenderer.cpp only build for Android, so the desktop test run checks what the
corrections must keep true: a returned-to-menu match is rebuilt, the head is seated over the spawn once per match,
the puzzle 3 stain is drawn as a decal, puzzle 2 shows the authoritative doses, L3 sprints, hands behind walls are
not drawn, the platform is climbable and the approved watch / HeadWallGuard are untouched.
"""
import json
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
ENTRY = (ROOT / "src/platform/android/QuestEntry.cpp").read_text(encoding="utf-8")
RENDERER = (ROOT / "src/platform/android/QuestSceneRenderer.cpp").read_text(encoding="utf-8")


def body(source: str, name: str) -> str:
    start = source.index(f"void {name}(")
    return source[start:source.index("\n\t}\n", start)]


class RestartAndSpawn(unittest.TestCase):
    def test_main_menu_ends_the_match(self):
        self.assertIn("RestartRun();", body(ENTRY, "ReturnTitle"))

    def test_restart_resets_world_and_session_state(self):
        restart = body(ENTRY, "RestartRun")
        for needed in ("StopNetwork();", "physicsScene_->ReleaseGrab();", "InitializeSlidingPuzzle();",
                       "InitializeBroomPuzzle();", "InitializeChemicalPuzzle(true);", "runClock_ = {};",
                       "keyInventory_.Reset();", "storyJournal_.Reset();", "virtualOrigin_ = {};",
                       "spawnPlaced_ = false;", "sprintState_ = {};", "puzzleCodeEntryOpen_ = puzzleCodePending_ = false;",
                       "puzzleNotice_.clear()", "subtitles_.Clear();", "audio_.stopAllOneShots();"):
            self.assertIn(needed, restart)

    def test_preferences_are_not_part_of_the_reset(self):
        restart = body(ENTRY, "RestartRun")
        for kept in ("subtitlesOn_", "masterVolume_", "comfort_", "tutorialDone_", "textScaleIndex_", "watchSound_"):
            self.assertNotIn(kept, restart)

    def test_head_is_seated_over_the_spawn_independently_of_the_clock(self):
        begin = body(ENTRY, "BeginPlay")
        first = begin[begin.index("if (first) {"):begin.index("if (!spawnPlaced_")]
        self.assertNotIn("virtualOrigin_.translation", first, "spawn placement must not depend on the run clock state")
        self.assertIn("if (!spawnPlaced_ && headOrientationValid_)", begin)
        self.assertIn("if (!titleMode_ && !spawnPlaced_", ENTRY)


class Puzzle3Rendering(unittest.TestCase):
    def test_stain_and_code_are_decals_not_opaque_models(self):
        self.assertEqual(RENDERER.count("rendering::IsBloodDecalObject(object.id)"), 2, "both render paths")
        self.assertIn("DrawStainDecals(", RENDERER)
        self.assertIn("uInk", RENDERER)
        self.assertIn("object.material.runtimeTintEnabled ? object.material.runtimeTint.x : 1.0f", RENDERER)

    def test_both_paths_clear_and_draw_the_decal_list(self):
        self.assertEqual(RENDERER.count("impl_->stainDecals.clear();"), 2)
        self.assertEqual(RENDERER.count("impl_->DrawStainDecals("), 2)


class Puzzle2Feedback(unittest.TestCase):
    def test_counter_reads_the_authoritative_puzzle(self):
        lines = body(ENTRY, "ChemicalContextLines") if "void ChemicalContextLines(" in ENTRY else ENTRY[ENTRY.index("ChemicalContextLines(const glm::vec4&"):]
        self.assertIn("getActuales()", lines[:2500])
        self.assertNotRegex(lines[:2500], r"getObjetivo\(\)")

    def test_notice_and_highlight_exist(self):
        for needed in ("Mezcla correcta. Recoge la tarjeta verde del laboratorio.", "Mezcla incorrecta. El recipiente se ha vaciado",
                       "La tarjeta verde está a tu espalda", "Lleva la mezcla al escáner", "puzzle2HighlightObjects_"):
            self.assertIn(needed, ENTRY)

    def test_note_names_the_six_flasks_without_amounts(self):
        notes = (ROOT / "src/gameplay/story/Notes.h").read_text(encoding="utf-8")
        flower = notes[notes.index("story_flower_note"):notes.index("story_maze_note")]
        for needed in ("seis frascos", "Grip", "escáner", "tarjeta verde"):
            self.assertIn(needed, flower)
        self.assertIsNone(re.search(r"\d", flower), "the note never writes an amount")


class SprintAndHands(unittest.TestCase):
    def test_l3_is_polled_and_gates_the_speed(self):
        self.assertIn("PollBooleanButton(leftStickClickAction_, leftHandPath_, leftStickClickDown_, input_.leftStickClick)", ENTRY)
        gameplay = body(ENTRY, "UpdateGameplay")
        self.assertIn("vr::sprint::Step(sprintState_, input_.leftStickClick.down, sprintAllowed", gameplay)
        self.assertIn("comfort_.locomotion == vr::input::LocomotionMode::Continuous", gameplay)
        self.assertIn("sprintState_ = {};", gameplay)

    def test_hands_behind_walls_are_hidden_not_blocked(self):
        self.assertIn("handRenderer_.SetSuppressed(", ENTRY)
        self.assertNotIn("SetSuppressed", (ROOT / "src/vr/HeadWallGuard.h").read_text(encoding="utf-8"))


class SceneAndApprovedParts(unittest.TestCase):
    def test_platform_top_is_within_the_player_step(self):
        scene = json.loads((ROOT / "assets/scenes/aula_informatica_calibrada.json").read_text(encoding="utf-8-sig"))
        found = []

        def walk(node):
            if isinstance(node, dict):
                if node.get("id") == "obj_table" and node.get("physics", {}).get("type") == "static" and node["position"][1] < -8:
                    found.append(node)
                for value in node.values():
                    walk(value)
            elif isinstance(node, list):
                for value in node:
                    walk(value)
        walk(scene)
        self.assertEqual(len(found), 1)
        table = found[0]
        top = table["position"][2] + (table["physics"]["halfSize"][2] + table["physics"]["offset"][2]) * table["scale"][2]
        floor = scene["playerSpawn"]["feetPosition"][2]
        world = (ROOT / "src/physics/PhysicsWorld.h").read_text(encoding="utf-8")
        step = float(re.search(r"AlturaEscalon = ([0-9.]+)f", world).group(1))
        self.assertLessEqual(top - floor, step, "the classroom platform must be climbable with the existing step height")
        self.assertEqual(step, 0.10, "the global step height is not raised")

    def test_approved_watch_and_head_guard_unchanged(self):
        import subprocess
        for path in ("src/vr/VrWatchModel.h", "src/vr/HeadWallGuard.h", "src/platform/android/QuestWatchRenderer.cpp"):
            diff = subprocess.run(["git", "diff", "--stat", "v7.2-pre-merge-checkpoint", "--", path], cwd=ROOT,
                                  capture_output=True, text=True)
            if diff.returncode != 0:
                self.skipTest("checkpoint tag not available")
            self.assertEqual(diff.stdout.strip(), "", f"{path} was approved on the headset and must not change")


if __name__ == "__main__":
    unittest.main()
