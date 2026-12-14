"""Synthesize the original EscapeTheUAB mission plaque chime (two soft falling-then-held notes)."""

import math
from pathlib import Path
import struct
import wave


RATE = 22_050
OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "audio" / "sfx" / "plaque.wav"


def note(time, onset, duration, frequency, gain):
    time -= onset
    if not 0 <= time < duration:
        return 0.0
    envelope = min(1.0, time / 0.012) * (1.0 - time / duration) ** 2
    return gain * envelope * (0.82 * math.sin(math.tau * frequency * time)
                              + 0.18 * math.sin(math.tau * frequency * 2.01 * time))


def main():
    notes = [(0.0, 0.45, 392.0, 0.16), (0.11, 0.55, 587.33, 0.14)]
    samples = [round(32_767 * sum(note(i / RATE, *n) for n in notes)) for i in range(round(0.68 * RATE))]
    with wave.open(str(OUTPUT), "wb") as cue:
        cue.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        cue.writeframes(struct.pack(f"<{len(samples)}h", *samples))


if __name__ == "__main__":
    main()
