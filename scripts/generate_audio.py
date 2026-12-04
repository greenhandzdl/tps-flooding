#!/usr/bin/env python3
"""Generate small, replaceable PCM16 placeholders for Island Roam."""
from pathlib import Path
import math
import random
import struct
import wave

RATE = 22050
OUT = Path(__file__).resolve().parents[1] / "assets" / "audio"
OUT.mkdir(parents=True, exist_ok=True)
random.seed(1337)


def write(name, seconds, voice):
    frames = bytearray()
    for i in range(int(RATE * seconds)):
        t = i / RATE
        value = max(-0.95, min(0.95, voice(t, seconds)))
        frames += struct.pack("<h", int(value * 32767))
    with wave.open(str(OUT / name), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(RATE)
        wav.writeframes(frames)


def pad(notes, brightness=0.0):
    def voice(t, duration):
        fade = min(1.0, t / 1.2, (duration - t) / 1.2)
        value = 0.0
        for index, note in enumerate(notes):
            value += math.sin(2 * math.pi * note * t + index * 0.7) / len(notes)
            value += 0.18 * math.sin(2 * math.pi * note * 2 * t + index) / len(notes)
        pulse = 0.85 + 0.15 * math.sin(2 * math.pi * 0.125 * t)
        return value * fade * pulse * (0.24 + brightness)
    return voice


def tone(freq, duration, amp=0.35):
    def voice(t, total):
        env = min(1.0, t / 0.015) * max(0.0, 1.0 - t / total)
        return amp * env * (math.sin(2 * math.pi * freq * t)
                            + 0.25 * math.sin(2 * math.pi * freq * 2.01 * t))
    return voice


def noise(duration, amp=0.25):
    values = [random.uniform(-1.0, 1.0) for _ in range(int(RATE * duration) + 1)]
    def voice(t, total):
        index = min(int(t * RATE), len(values) - 1)
        env = min(1.0, t / 0.02) * max(0.0, 1.0 - t / total)
        return amp * env * values[index]
    return voice


def melody(notes, step, amp=0.30):
    def voice(t, total):
        index = min(int(t / step), len(notes) - 1)
        local = t - index * step
        env = min(1.0, local / 0.025) * max(0.0, 1.0 - local / step)
        return amp * env * math.sin(2 * math.pi * notes[index] * local)
    return voice


def sweep(duration, amp, bright=0.35):
    raw = [random.uniform(-1.0, 1.0) for _ in range(int(RATE * duration) + 32)]
    smooth = []
    for i in range(len(raw)):
        begin = max(0, i - 12)
        smooth.append(sum(raw[begin:i + 1]) / (i - begin + 1))
    def voice(t, total):
        index = min(int(t * RATE), len(smooth) - 1)
        env = math.sin(math.pi * t / total) ** 0.75
        chirp = math.sin(2 * math.pi * (180 * t + 900 * t * t / total))
        return amp * env * ((1.0 - bright) * smooth[index] + bright * chirp)
    return voice


def water_loop(duration):
    raw = [random.uniform(-1.0, 1.0) for _ in range(int(RATE * duration) + 32)]
    smooth = []
    for i in range(len(raw)):
        begin = max(0, i - 20)
        smooth.append(sum(raw[begin:i + 1]) / (i - begin + 1))
    def voice(t, total):
        index = min(int(t * RATE), len(smooth) - 1)
        env = min(1.0, t / 0.5, (total - t) / 0.5)
        return 0.08 * env * smooth[index] * (0.75 + 0.25 * math.sin(2 * math.pi * 0.7 * t))
    return voice


write("menu_ambient.wav", 8.0, pad([130.81, 164.81, 196.00, 246.94]))
write("island_ambient.wav", 8.0, pad([110.00, 146.83, 174.61, 220.00], 0.03))
write("ui_click.wav", 0.09, tone(880.0, 0.09, 0.22))
write("attack.wav", 0.24, noise(0.24, 0.30))
write("hit.wav", 0.18, tone(145.0, 0.18, 0.42))
write("hurt.wav", 0.34, tone(92.0, 0.34, 0.38))
write("enemy_down.wav", 0.48, melody([220.0, 174.61, 130.81], 0.16, 0.28))
write("victory.wav", 1.20, melody([261.63, 329.63, 392.00, 523.25], 0.24, 0.30))
write("defeat.wav", 1.20, melody([220.0, 196.0, 164.81, 130.81], 0.28, 0.28))
write("water_ambient.wav", 4.0, water_loop(4.0))
write("splash_enter.wav", 0.46, sweep(0.46, 0.42, 0.22))
write("splash_exit.wav", 0.32, sweep(0.32, 0.30, 0.18))
write("swim_stroke.wav", 0.36, sweep(0.36, 0.20, 0.30))
write("slash.wav", 0.28, sweep(0.28, 0.36, 0.52))
for path in sorted(OUT.glob("*.wav")):
    print(f"{path.relative_to(OUT.parent.parent)} {path.stat().st_size} bytes")
