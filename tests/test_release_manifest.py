import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import release_manifest as rm  # noqa: E402


class ReleaseManifestTests(unittest.TestCase):
    def test_hash_size_and_url_come_from_the_real_file(self):
        with tempfile.TemporaryDirectory() as folder:
            apk = Path(folder) / "EscapeTheUAB-quest.apk"
            apk.write_bytes(b"apk-bytes")
            channel = rm.build_channel("0.2.0", "abc1234", [("quest-arm64", apk)], "https://example.invalid/dl/", "0.1.0-dev", "notes", "2026-12-10T00:00:00Z")
            artifact = channel["artifacts"][0]
            self.assertEqual(artifact["sha256"], hashlib.sha256(b"apk-bytes").hexdigest())
            self.assertEqual(artifact["size"], 9)
            self.assertEqual(artifact["url"], "https://example.invalid/dl/EscapeTheUAB-quest.apk")
            self.assertEqual(channel["minimumCompatible"], "0.1.0-dev")

    def test_channels_merge_without_losing_the_other(self):
        with tempfile.TemporaryDirectory() as folder:
            apk = Path(folder) / "a.apk"
            apk.write_bytes(b"x")
            stable = rm.build_channel("0.2.0", "a", [("quest-arm64", apk)], "", "", "")
            experimental = rm.build_channel("0.3.0-dev", "b", [("quest-arm64", apk)], "", "", "")
            manifest = rm.update_manifest(None, "stable", stable)
            manifest = rm.update_manifest(manifest, "experimental", experimental)
            self.assertEqual(manifest["schema"], 1)
            self.assertEqual(manifest["channels"]["stable"]["version"], "0.2.0")
            self.assertEqual(manifest["channels"]["experimental"]["version"], "0.3.0-dev")
            self.assertNotIn("url", manifest["channels"]["stable"]["artifacts"][0])

    def test_invalid_input_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            apk = Path(folder) / "a.apk"
            apk.write_bytes(b"x")
            with self.assertRaises(ValueError):
                rm.build_channel("not-a-version", "a", [("quest-arm64", apk)], "", "", "")
            with self.assertRaises(FileNotFoundError):
                rm.build_channel("1.0.0", "a", [("quest-arm64", Path(folder) / "missing.apk")], "", "", "")
            with self.assertRaises(ValueError):
                rm.build_channel("1.0.0", "a", [], "", "", "")


if __name__ == "__main__":
    unittest.main()
