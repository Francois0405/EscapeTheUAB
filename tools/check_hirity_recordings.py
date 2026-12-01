#!/usr/bin/env python3
"""List the new Hirity recordings that are missing or do not have an Ogg header."""
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]


def main() -> int:
    catalog = json.loads((ROOT / 'assets/subtitles/hirity.json').read_text(encoding='utf-8'))
    pending = 0
    for line in catalog['lines']:
        if 'recording_tone' not in line:
            continue
        path = ROOT / line['audio']
        if not path.is_file():
            print(f"MISSING {line['id']}: {line['audio']}")
            pending += 1
        else:
            with path.open('rb') as audio:
                if audio.read(4) != b'OggS':
                    print(f"INVALID {line['id']}: {line['audio']} (not an Ogg container)")
                    pending += 1
    print(f'{pending} recording(s) missing or invalid; human listening is still required.')
    return 1 if pending else 0


if __name__ == '__main__':
    sys.exit(main())
