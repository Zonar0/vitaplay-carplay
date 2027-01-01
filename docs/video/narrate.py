"""Reads the sentences of the video aloud with Kokoro, a free synthetic voice that runs on the computer.

make_video <work folder> lines | python narrate.py <model folder> <work folder> [voice] [speed]

The model folder holds kokoro-v1.0.onnx and voices-v1.0.bin, from
https://github.com/thewh1teagle/kokoro-onnx/releases (pip install kokoro-onnx).
"""
import os
import re
import subprocess
import sys
import wave

import numpy as np
from kokoro_onnx import Kokoro

# espeak writes the sounds one way, the voice learned them another way (the alphabet of "misaki", American English).
ALPHABET = [
    ("ʔn", "tᵊn"), ("ʔ", "t"), ("aɪ", "I"), ("aʊ", "W"), ("eɪ", "A"), ("oʊ", "O"), ("ɔɪ", "Y"), ("dʒ", "ʤ"), ("tʃ", "ʧ"),
    ("ɚ", "əɹ"), ("ɹɹ", "ɹ"), ("ɐ", "ə"), ("ɜːɹ", "ɜɹ"), ("ɜː", "ɜɹ"), ("ɪə", "iə"), ("ː", ""), ("ɾ", "T"),
]
# Words that espeak glues together, and names it cannot guess.
WORDS = [
    (r"(ɪn|ɔn|ðæt)(ð[əɪ])\b", r"\1 \2"), (r"ðˈætwˌʌn", "ðˈæt wˌʌn"), (r"\bəvə\b", "əv ə"), (r"\bfəɹə\b", "fəɹ ə"),
    (r"vˈiTə plˈA", "vˈiTəplˌA"), (r"vˈiTə ʃˈɛl", "vˈiTəʃˌɛl"), (r"vˈiTə kəntɹˈOl", "vˈiTə kəntɹˌOl"),
    (r"kˈɑɹ plˈA", "kˈɑɹplˌA"), (r"ˈI fˈOn", "ˈIfˌOn"), (r"hi ˈɛŋkˈɑku", "hˈɛnkɑkˌu"), (r"ɛnsˈO", "ˈɛnsO"),
    (r"kənfˈɪɡ", "kˈɑnfɪɡ"), (r"hˈɑtspɑt", "hˈɑtspˌɑt"),
]
LEVEL = -17.0  # average level of the spoken parts, in dB
PEAK = -1.5


def phonemes(k, text, lang):
    """The sounds of a sentence, in the voice's own alphabet."""
    said = k.tokenizer.phonemize(text, lang)
    if lang == "en-us":
        for a, b in ALPHABET:
            said = said.replace(a, b)
        for a, b in WORDS:
            said = re.sub(a, b, said)
    assert said == k.tokenizer.known(said), said
    return said


def level(x, rate):
    """Same loudness everywhere, measured where somebody is speaking. The few louder instants are turned down, not clipped."""
    n = rate // 50
    blocks = np.array([np.mean(x[i:i + n] ** 2) for i in range(0, len(x) - n, n)])
    spoken = blocks[blocks > blocks.max() * 1e-3]
    x = x * 10 ** (LEVEL / 20) / np.sqrt(spoken.mean())
    top, n = 10 ** (PEAK / 20), rate // 200 * 2 + 1  # looks 5 ms ahead and behind
    need = np.minimum(1, top / np.maximum(np.abs(x), 1e-9))
    need = np.lib.stride_tricks.sliding_window_view(np.pad(need, n - 1, constant_values=1), n).min(1)
    soft = np.hanning(n + 2)[1:-1]
    return x * np.convolve(need, soft / soft.sum(), "valid")


def save(x, rate, work, name):
    """As the video program wants it: 44.1 kHz, 16 bits."""
    raw = os.path.join(work, name + "-raw.wav")
    with wave.open(raw, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    subprocess.run(["/usr/bin/afconvert", "-f", "WAVE", "-d", "LEI16@44100", raw, os.path.join(work, name + ".wav")], check=True)
    os.remove(raw)


def main():
    model, work = sys.argv[1:3]
    voice = sys.argv[3] if len(sys.argv) > 3 else "af_heart"
    speed = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
    lang = "en-gb" if voice[0] == "b" else "en-us"
    k = Kokoro(os.path.join(model, "kokoro-v1.0.onnx"), os.path.join(model, "voices-v1.0.bin"))
    for row in sys.stdin.read().splitlines():
        name, text = row.split("\t")
        said = phonemes(k, text, lang)
        x, rate = k.create(said, voice=voice, speed=speed, lang=lang, is_phonemes=True)
        x = level(np.asarray(x, dtype=np.float64), rate)
        save(x, rate, work, name)
        print(f"{name}  {len(x) / rate:5.2f} s  {said}", file=sys.stderr)


if __name__ == "__main__":
    main()
