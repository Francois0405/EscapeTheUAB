#!/usr/bin/env python3
"""Convert selected Hiro WAV takes to runtime Ogg without changing the source WAVs."""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets/audio/hirity/AudiosNuevosHirity"
DEST = ROOT / "assets/audio/hirity/dialogue"
TAKES = {
    2: "intro/awake_new.ogg",
    4: "intro/phone.ogg",
    5: "intro/phone_reminder_2.ogg",
    6: "intro/phone_reminder_3.ogg",
    7: "intro/flashlight_generic.ogg",
    21: "interaction/grab.ogg",
    24: "interaction/throw.ogg",
    30: "search/lost.ogg",
    33: "search/follow.ogg",
    # Staged only: no game event is attached until the approved terror beat exists.
    41: "terror/sequence_41.ogg",
    42: "terror/sequence_42.ogg",
    43: "terror/sequence_43.ogg",
}


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify previously converted Ogg files")
    args = parser.parse_args()
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg and not args.check:
        parser.error("ffmpeg is required only for this build-time conversion")
    rows = []
    for take, relative in TAKES.items():
        source = SOURCE / f"audioHirity-{take:02d}.wav"
        target = DEST / relative
        if not source.is_file():
            raise FileNotFoundError(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        if not args.check:
            # Deterministic settings; no normalization or alteration of Hiro's performance.
            subprocess.run([ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", str(source),
                            "-vn", "-ac", "2", "-c:a", "libvorbis", "-q:a", "5", str(target)], check=True)
        if not target.is_file() or target.read_bytes()[:4] != b"OggS":
            raise RuntimeError(f"not an Ogg file: {target}")
        rows.append({"take": take, "source": source.relative_to(ROOT).as_posix(), "source_sha256": sha(source),
                     "ogg": target.relative_to(ROOT).as_posix(), "ogg_sha256": sha(target),
                     "bytes": target.stat().st_size})
    report = ROOT / "build/hirity-audio-analysis/conversion-manifest.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps({"codec": "Vorbis", "quality": 5, "takes": rows}, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(rows)} Ogg files; manifest: {report}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
