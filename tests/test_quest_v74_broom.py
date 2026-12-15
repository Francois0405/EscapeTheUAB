#!/usr/bin/env python3
"""V7.4 contract: puzzle 3 cleaning must run offline on Quest (QuestEntry.cpp only builds for Android)."""
import json
import os
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
ENTRY = (ROOT / "src/platform/android/QuestEntry.cpp").read_text(encoding="utf-8")


def broom_body() -> str:
    start = ENTRY.index("void UpdateNetworkBroomPuzzle(")
    return ENTRY[start:ENTRY.index("void UpdateNetworkChemicalPuzzle()", start)]


class BroomRoles(unittest.TestCase):
    def test_no_host_only_early_return_before_cleaning(self):
        body = broom_body()
        client_end = body.index("PlanBroomUpdate")
        self.assertNotIn("if (!networkGame_.IsHosting()) return;", body[:body.index("UpdateBroomCleaning")],
                         "a host-only return before the cleaning call blocks offline Quest (IsHosting() is false offline)")
        self.assertGreater(body.index("UpdateBroomCleaning"), client_end)

    def test_network_work_is_gated_by_the_plan(self):
        body = broom_body()
        self.assertIn("if (!plan.processNetwork) return;", body)
        self.assertLess(body.index("UpdateBroomCleaning"), body.index("if (!plan.processNetwork) return;"))
        self.assertLess(body.index("if (!plan.processNetwork) return;"), body.index("PublishBroomPuzzleState"))

    def test_clients_never_clean(self):
        body = broom_body()
        self.assertLess(body.index("IsClient()"), body.index("PlanBroomUpdate"))

    def test_call_site_passes_shared_run_for_host_menu(self):
        self.assertIn("UpdateNetworkBroomPuzzle(static_cast<float>(runDeltaSeconds), runActive, sharedHostRunning)", ENTRY)

    def test_diagnostic_is_opt_in_and_rate_limited(self):
        self.assertIn("debug.escapetheuab.broom", ENTRY)
        self.assertIn("broomDiagNextLog_", ENTRY)


class HirityAudio(unittest.TestCase):
    def test_puzzle3_dialogues_have_audio(self):
        data = json.loads((ROOT / "assets/subtitles/hirity.json").read_text(encoding="utf-8"))
        entries = next(v for v in data.values() if isinstance(v, list))
        for entry_id in ("puzzle3.code_found", "puzzle3.solved"):
            entry = next(e for e in entries if e["id"] == entry_id)
            path = ROOT / entry["audio"]
            self.assertTrue(path.exists(), entry_id)
            self.assertEqual(path.read_bytes()[:4], b"OggS")


if __name__ == "__main__":
    unittest.main()
