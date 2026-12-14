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
    1: "ambient/joke_01.ogg",
    2: "intro/awake_new.ogg",
    3: "intro/stand_up.ogg",
    4: "intro/phone.ogg",
    5: "intro/phone_reminder_2.ogg",
    6: "intro/phone_reminder_3.ogg",
    7: "intro/flashlight_generic.ogg",
    8: "intro/flashlight_keyboard_08.ogg",
    9: "intro/throw_keyboard_09.ogg",
    10: "intro/lets_go.ogg",
    11: "ambient/strange_11.ogg",
    12: "ambient/silence_12.ogg",
    13: "ambient/terror_heard.ogg",
    14: "ambient/search_14.ogg",
    15: "ambient/door_15.ogg",
    16: "ambient/closed_16.ogg",
    17: "ambient/appearances_17.ogg",
    18: "ambient/behind_18.ogg",
    19: "ambient/forever_19.ogg",
    20: "ambient/forever_20.ogg",
    21: "interaction/grab.ogg",
    22: "interaction/held_22.ogg",
    23: "interaction/carried_23.ogg",
    24: "interaction/throw.ogg",
    25: "interaction/throw_25.ogg",
    26: "interaction/impact_26.ogg",
    27: "interaction/impact_27.ogg",
    28: "interaction/impact_28.ogg",
    29: "search/wait_29.ogg",
    30: "search/lost.ogg",
    31: "search/ignored_31.ogg",
    32: "search/hidden_32.ogg",
    33: "search/follow.ogg",
    34: "progress/painting_34.ogg",
    35: "progress/order_35.ogg",
    36: "progress/success_36.ogg",
    37: "progress/clean_37.ogg",
    38: "progress/lamp_38.ogg",
    39: "progress/exit_39.ogg",
    40: "terror/escape_40.ogg",
    # Staged only: no game event is attached until the approved terror beat exists.
    41: "terror/sequence_41.ogg",
    42: "terror/sequence_42.ogg",
    43: "terror/sequence_43.ogg",
    44: "terror/rescue_44.ogg",
    45: "reaction/voice_45.ogg",
    46: "reaction/voice_46.ogg",
    47: "reaction/voice_47.ogg",
    48: "reaction/voice_48.ogg",
    49: "reaction/voice_49.ogg",
    50: "appear/anotop_50.ogg",
    51: "story/hello_51.ogg",
    52: "story/grab_me_keyboard_52.ogg",
    53: "story/well_done_53.ogg",
    54: "search/where_54.ogg",
    55: "search/come_55.ogg",
    56: "interaction/damage_short_56.ogg",
    57: "../damage/damegehiritylong.ogg",
    58: "../../sfx/knock_table_58.ogg",
    60: "../../sfx/whistle_60.ogg",
    61: "ambient/joke_61.ogg",
    62: "ambient/song_62.ogg",
    64: "ambient/song_64.ogg",
}
# Conservative peak-safe correction for two unusually quiet replacement takes.
# No compression is applied to whispers or expressive dynamics.
GAIN_DB = {55: 3.0, 56: 2.0, 58: 4.0}
# Sounds placed in the world by the spatial mixer need a single channel.
MONO = {58, 60}


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify previously converted Ogg files")
    parser.add_argument("--only", type=int, nargs="*", help="convert/check only these take numbers")
    args = parser.parse_args()
    ffmpeg = shutil.which("ffmpeg")
    ffprobe = shutil.which("ffprobe")
    if not ffmpeg and not args.check:
        parser.error("ffmpeg is required only for this build-time conversion")
    if not ffprobe:
        parser.error("ffprobe is required to verify the runtime codec")
    rows = []
    for take, relative in TAKES.items():
        if args.only is not None and take not in args.only:
            continue
        source = SOURCE / f"audioHirity-{take:02d}.wav"
        target = (DEST / relative).resolve()
        if not source.is_file():
            raise FileNotFoundError(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        if not args.check:
            command = [ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", str(source), "-vn"]
            if take in GAIN_DB:
                command.extend(["-af", f"volume={GAIN_DB[take]:g}dB"])
            command.extend(["-ac", "1" if take in MONO else "2", "-c:a", "libvorbis", "-q:a", "5", str(target)])
            subprocess.run(command, check=True)
        if not target.is_file() or target.read_bytes()[:4] != b"OggS":
            raise RuntimeError(f"not an Ogg file: {target}")
        codec = subprocess.check_output([ffprobe, "-v", "error", "-select_streams", "a:0",
            "-show_entries", "stream=codec_name", "-of", "default=noprint_wrappers=1:nokey=1",
            str(target)], text=True).strip()
        if codec != "vorbis":
            raise RuntimeError(f"expected Ogg Vorbis, got {codec!r}: {target}")
        rows.append({"take": take, "gain_db": GAIN_DB.get(take, 0.0),
                     "source": source.relative_to(ROOT).as_posix(), "source_sha256": sha(source),
                     "ogg": target.relative_to(ROOT).as_posix(), "ogg_sha256": sha(target),
                     "bytes": target.stat().st_size})
    report = ROOT / "build/hirity-audio-analysis/conversion-manifest.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps({"codec": "Vorbis", "quality": 5, "takes": rows}, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(rows)} Ogg files; manifest: {report}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
