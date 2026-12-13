"""Synthesize the original EscapeTheUAB door lock cues."""

import math
from pathlib import Path
import struct
import wave


RATE = 22_050
OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "audio" / "sfx"


def tap(time, onset, duration, frequency, gain):
    time -= onset
    if not 0 <= time < duration:
        return 0.0
    attack = min(1.0, time / 0.004)
    decay = (1.0 - time / duration) ** 3
    fundamental = math.sin(math.tau * frequency * time)
    overtone = math.sin(math.tau * frequency * 2.37 * time)
    return gain * attack * decay * (0.8 * fundamental + 0.2 * overtone)


def write_cue(filename, duration, taps):
    samples = [
        round(32_767 * sum(tap(index / RATE, *parameters) for parameters in taps))
        for index in range(round(duration * RATE))
    ]
    with wave.open(str(OUTPUT / filename), "wb") as cue:
        cue.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        cue.writeframes(struct.pack(f"<{len(samples)}h", *samples))


def main():
    write_cue("door_locked.wav", 0.115, [(0, 0.10, 290, 0.15)])
    write_cue("door_unlock.wav", 0.165, [(0, 0.09, 490, 0.18), (0.045, 0.11, 760, 0.20)])


if __name__ == "__main__":
    main()
