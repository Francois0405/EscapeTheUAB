#!/usr/bin/env python3
"""List the new Hirity recordings that are missing or do not have an Ogg header."""
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]


def main() -> int:
    catalog = json.loads((ROOT / 'assets/subtitles/hirity.json').read_text(encoding='utf-8'))
    pending = 0
    entries = [line for line in catalog['lines'] if 'recording_tone' in line]
    ids = [line['id'] for line in entries]
    paths = [line['audio'] for line in entries]
    # The catalogue has gained puzzle 3 lines; validate its live contract
    # instead of freezing a historical count of 37 recordings.
    if not entries or len(ids) != len(set(ids)) or len(paths) != len(set(paths)):
        print('INVALID CATALOG: dialogue IDs and audio paths must be distinct')
        return 2
    guide = (ROOT / 'GUION_GRABACION_HIRITY.md').read_text(encoding='utf-8')
    for line in entries:
        relative = line['audio']
        if not relative.startswith('assets/audio/hirity/dialogue/') or not relative.endswith('.ogg') or '..' in Path(relative).parts:
            print(f"INVALID PATH {line['id']}: {relative}")
            return 2
        if sum(row.startswith(f"| `{line['id']}` |") for row in guide.splitlines()) != 1 or relative.removeprefix('assets/audio/hirity/dialogue/') not in guide:
            print(f"INVALID GUIDE {line['id']}: missing or duplicate entry")
            return 2
    for line in entries:
        path = ROOT / line['audio']
        if not path.is_file():
            print(f"MISSING {line['id']}: {line['audio']}")
            pending += 1
        else:
            with path.open('rb') as audio:
                header = audio.read(65536)
                if not header.startswith(b'OggS') or b'\x01vorbis' not in header:
                    print(f"INVALID {line['id']}: {line['audio']} (not an Ogg Vorbis header)")
                    pending += 1
    print(f'{pending} recording(s) missing or invalid; human listening is still required.')
    return 1 if pending else 0


if __name__ == '__main__':
    sys.exit(main())
