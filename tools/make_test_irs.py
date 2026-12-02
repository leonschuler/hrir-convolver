"""Generates simple impulse responses for testing the convolver by ear.

    python3 tools/make_test_irs.py      -> writes test-data/irs/*.wav (48 kHz, 16-bit, mono)

impulse.wav     a single 1 at t = 0. Convolving with it changes nothing:
                output must sound EXACTLY like the input.
echo_250ms.wav  1 at t = 0, 0.5 at t = 250 ms: you hear every sound twice.
room_1s.wav     direct sound + exponentially decaying noise (RT60 = 1 s):
                a crude but convincing synthetic room.
"""
import math, os, random, struct, wave

RATE = 48000
OUT = os.path.join(os.path.dirname(__file__), "..", "test-data", "irs")


def write_wav(name, samples):
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)                       # 16-bit
        f.setframerate(RATE)
        clipped = (max(-1.0, min(1.0, s)) for s in samples)
        f.writeframes(b"".join(struct.pack("<h", int(s * 32767)) for s in clipped))
    print(f"wrote {name}: {len(samples)} samples ({1000 * len(samples) / RATE:.0f} ms)")


# 1. Unit impulse
write_wav("impulse.wav", [1.0])

# 2. Echo
echo = [0.0] * int(0.25 * RATE + 1)
echo[0], echo[-1] = 1.0, 0.5
write_wav("echo_250ms.wav", echo)

# 3. Synthetic room: amplitude falls by 60 dB in RT60 seconds -> exp(-6.91 * t / RT60)
random.seed(1)
rt60, length = 1.0, int(1.2 * RATE)
room = [0.03 * random.uniform(-1, 1) * math.exp(-6.91 * (n / RATE) / rt60) for n in range(length)]
room[0] = 1.0                                   # direct sound
write_wav("room_1s.wav", room)
