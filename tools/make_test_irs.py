"""Generates simple impulse responses for testing the convolver by ear.

    python3 tools/make_test_irs.py      -> writes test-data/irs/*.wav (48 kHz, 16-bit)

impulse.wav     a single 1 at t = 0. Convolving with it changes nothing:
                output must sound EXACTLY like the input.
echo_250ms.wav  1 at t = 0, 0.5 at t = 250 ms: you hear every sound twice.
room_1s.wav     direct sound + exponentially decaying noise (RT60 = 1 s):
                a crude but convincing synthetic room.

Stereo "fake HRIRs" (channel 1 = left ear, channel 2 = right ear) for Task 2c,
until we have a measured dataset. They model only the two biggest cues:
  ITD (interaural time difference): the far ear hears the sound ~0.65 ms later
  ILD (interaural level difference): the head shadows the far ear, mostly at
       high frequencies -> far ear is quieter and low-pass filtered
fake_hrir_left_90.wav   source hard left
fake_hrir_front_0.wav   source straight ahead (both ears identical)
fake_hrir_right_90.wav  source hard right
"""
import math, os, random, struct, wave

RATE = 48000
OUT = os.path.join(os.path.dirname(__file__), "..", "test-data", "irs")


def write_wav(name, *channels):
    """One list of samples per channel (all the same length)."""
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name), "wb") as f:
        f.setnchannels(len(channels))
        f.setsampwidth(2)                       # 16-bit
        f.setframerate(RATE)
        frames = zip(*channels)                 # interleave: L R L R ...
        f.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767))
                               for frame in frames for s in frame))
    n = len(channels[0])
    print(f"wrote {name}: {len(channels)} ch, {n} samples ({1000 * n / RATE:.1f} ms)")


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

# 4. Fake HRIRs (stereo)
ITD = int(0.00065 * RATE)                       # ~31 samples
LENGTH = 128


def near_ear():
    ir = [0.0] * LENGTH
    ir[0] = 1.0
    return ir


def far_ear(gain=0.35, smoothing=0.6):
    """Delayed, quieter and low-passed (one-pole filter) = head shadow."""
    ir, y = [0.0] * LENGTH, 0.0
    for n in range(LENGTH - ITD):
        x = gain if n == 0 else 0.0
        y = (1 - smoothing) * x + smoothing * y
        ir[ITD + n] = y
    return ir


write_wav("fake_hrir_left_90.wav", near_ear(), far_ear())
write_wav("fake_hrir_front_0.wav", near_ear(), near_ear())
write_wav("fake_hrir_right_90.wav", far_ear(), near_ear())
