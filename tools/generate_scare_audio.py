"""Synthesize the original EscapeTheUAB sting for the «No mires detrás de ti» apparition."""

import math
from pathlib import Path
import random
import struct
import wave


RATE = 22_050
SECONDS = 1.05
OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "audio" / "sfx" / "behind_scare.wav"


def main():
    noise = random.Random(18)  # fixed seed: the file is reproducible
    samples, rough = [], 0.0
    for index in range(round(SECONDS * RATE)):
        t = index / RATE
        attack = min(1.0, t / 0.008)
        tail = (1.0 - t / SECONDS) ** 1.6
        rough = 0.55 * rough + 0.45 * noise.uniform(-1.0, 1.0)
        # Dissonant cluster falling in pitch, a low thud and a short burst of rough noise.
        sweep = 1.0 - 0.22 * t
        cluster = sum(math.sin(math.tau * f * sweep * t + 2.4 * math.sin(math.tau * 31.0 * t))
                      for f in (622.0, 659.0, 933.0)) / 3.0
        thud = math.sin(math.tau * (74.0 - 30.0 * t) * t) * math.exp(-5.0 * t)
        burst = rough * math.exp(-9.0 * t)
        value = attack * tail * (0.46 * cluster + 0.50 * thud + 0.55 * burst)
        samples.append(round(32_767 * max(-0.82, min(0.82, value))))
    with wave.open(str(OUTPUT), "wb") as cue:
        cue.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        cue.writeframes(struct.pack(f"<{len(samples)}h", *samples))


if __name__ == "__main__":
    main()
