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
    u = min(1.0, max(0.0, t / duration))
    swing = math.sin(math.pi * u) ** 1.45
    # Stick/slip of a dry hinge with several metallic resonances.
    chatter = .35 + .65 * (0.5 + 0.5 * math.sin(TAU * (7.5*t + .9*math.sin(5*t)))) ** 2
    phase = TAU * (215*t + 24*math.sin(4.5*t) + 2.3*math.sin(16*t))
    hinge = (math.sin(phase) + .36*math.sin(2.07*phase) + .12*math.sin(4.19*phase))
    body = swing * chatter * (.10*hinge + .17*(noise-low) + .30*low)
    def impact(at, strength, decay, bass):
        dt = t - at
        if dt < 0: return 0.0
        env = math.exp(-dt*decay) * min(1.0, dt/.002)
        resonance = (.46*math.sin(TAU*bass*dt) + .19*math.sin(TAU*173*dt)
                     + .12*math.sin(TAU*630*dt))
        return strength * env * (resonance + .28*(noise-low) + .18*low)
    if closing:
        return body + impact(duration-.22, .90, 15, 57) + impact(duration-.145, .48, 47, 135)
    return body + impact(.045, .72, 39, 125) + impact(.115, .40, 48, 178)

def wind(t, duration, noise, low, slow):
    # No melody or infrasonic pulses, just diffuse distant air and soft gusts.
    gust = .65+.20*math.sin(TAU*t/4.7)+.12*math.sin(TAU*t/2.6)
    return gust * (.58*slow+.13*low+.025*noise)

if __name__ == "__main__":
    # Las pisadas reales CC0 se conservan; este generador solo escribe puertas y viento.
    generate("sfx/door_open.wav", 1.35, 241, lambda t,d,n,l,s: door(t,d,n,l,s,False), .82)
    generate("sfx/door_close.wav", 1.20, 242, lambda t,d,n,l,s: door(t,d,n,l,s,True), .88)
    generate("sfx/wind.wav", 10.0, 957, wind, .42)
