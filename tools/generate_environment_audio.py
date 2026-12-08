#!/usr/bin/env python3
"""Original procedural Foley for EscapeTheUAB (standard library only)."""
import math
import random
import struct
import wave
from pathlib import Path

RATE = 22050
ROOT = Path(__file__).resolve().parents[1] / "assets/audio"
TAU = 2 * math.pi

def generate(filename, seconds, seed, synth, peak):
    rng = random.Random(seed)
    values = []
    low = slow = 0.0
    for i in range(round(seconds * RATE)):
        t = i / RATE
        noise = rng.uniform(-1, 1)
        low += 0.085 * (noise - low)
        slow += 0.009 * (noise - slow)
        values.append(synth(t, seconds, noise, low, slow))
    scale = peak / max(0.001, max(abs(v) for v in values))
    # Short fade at both boundaries. Wind uses cyclic crossfade below instead.
    if filename.endswith("wind.wav"):
        n = RATE
        for i in range(n):
            f = i / n
            values[i] = values[-n + i] * (1-f) + values[i] * f
        values = values[:-n]
    else:
        for i in range(len(values)):
            values[i] *= min(1.0, i / (RATE * .006), (len(values)-1-i) / (RATE * .035))
    path = ROOT / filename
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, round(v * scale * 32767)))) for v in values))

def door(t, duration, noise, low, slow, closing):
    movement = math.sin(math.pi*t/duration)**1.5
    creak = (math.sin(TAU*(95*t+15*math.sin(3*t))) +
             .5*math.sin(TAU*(166*t+3*math.sin(13*t)))) * .05
    latch_time = duration-.11 if closing else .04
    latch = math.exp(-max(0,t-latch_time)*54) if t >= latch_time else 0
    return movement*(.38*low+.13*noise+creak) + latch*(.7*low+.23*noise+.23*math.sin(TAU*62*t))

def wind(t, duration, noise, low, slow):
    # No melody or infrasonic pulses, just diffuse distant air and soft gusts.
    gust = .65+.20*math.sin(TAU*t/4.7)+.12*math.sin(TAU*t/2.6)
    return gust * (.58*slow+.13*low+.025*noise)

if __name__ == "__main__":
    # Las pisadas reales CC0 se conservan; este generador solo escribe puertas y viento.
    generate("sfx/door_open.wav", 1.35, 241, lambda t,d,n,l,s: door(t,d,n,l,s,False), .62)
    generate("sfx/door_close.wav", 1.20, 242, lambda t,d,n,l,s: door(t,d,n,l,s,True), .70)
    generate("sfx/wind.wav", 10.0, 957, wind, .42)
