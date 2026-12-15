"""Efecto original del tramo final (V7.5): salpicadura breve + cortocircuito + apagado de servidores.

Sintetizado para EscapeTheUAB (semilla fija, sin muestras de terceros). PCM mono 16 bits, 22,05 kHz, ~2,6 s.
Uso: python tools/generate_final_sfx.py
"""
import pathlib
import wave

import numpy as np

RATE = 22050
OUT = pathlib.Path(__file__).resolve().parents[1] / "assets" / "audio" / "sfx" / "final_short_circuit.wav"


def envelope(n, attack, release):
    e = np.ones(n)
    a, r = max(1, int(attack * RATE)), max(1, int(release * RATE))
    e[:a] = np.linspace(0, 1, a)
    e[-r:] = np.minimum(e[-r:], np.linspace(1, 0, r))
    return e


def main():
    rng = np.random.default_rng(576)
    n = int(2.6 * RATE)
    t = np.arange(n) / RATE
    out = np.zeros(n)
    # 1) Salpicadura: ruido filtrado paso bajo con caida rapida (0 .. 0.35 s).
    m = int(0.35 * RATE)
    noise = rng.normal(0, 1, m)
    k = 24
    noise = np.convolve(noise, np.ones(k) / k, mode="same")
    out[:m] += 0.55 * noise * np.exp(-np.arange(m) / (0.09 * RATE))
    # 2) Cortocircuito: zumbido 100/300 Hz con crepitacion irregular (0.25 .. 1.9 s).
    start, stop = int(0.25 * RATE), int(1.9 * RATE)
    seg = t[start:stop] - t[start]
    buzz = 0.35 * np.sign(np.sin(2 * np.pi * 100 * seg)) * np.sin(2 * np.pi * 300 * seg) * np.exp(-seg / 0.9)
    crackle = np.zeros(stop - start)
    for _ in range(46):
        c = int(rng.integers(0, crackle.size - 400))
        burst = rng.normal(0, 1, 360) * np.exp(-np.arange(360) / 70.0)
        crackle[c:c + 360] += burst * float(rng.uniform(0.15, 0.6)) * np.exp(-c / (0.9 * RATE))
    out[start:stop] += buzz + 0.6 * crackle
    # 3) Apagado progresivo: tono descendente 220 -> 40 Hz (1.2 .. 2.6 s).
    s2 = int(1.2 * RATE)
    seg2 = t[s2:] - t[s2]
    freq = 220 * np.exp(-seg2 * 1.25)
    phase = 2 * np.pi * np.cumsum(freq) / RATE
    out[s2:] += 0.28 * np.sin(phase) * np.exp(-seg2 / 0.9)
    out *= envelope(n, 0.002, 0.25)
    out = np.tanh(1.4 * out) / np.tanh(1.4)
    out *= 0.85 / max(1e-6, np.abs(out).max())
    pcm = (out * 32767).astype("<i2")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(OUT), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    print(f"{OUT} ({OUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
