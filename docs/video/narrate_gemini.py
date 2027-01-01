"""Reads the video aloud with a Gemini voice, in one go, then cuts the recording into sentences.

  python narrate_gemini.py ask <lines.txt> <recording.wav>
      sends the text to Google and saves the recording. The key comes from GEMINI_API_KEY.
  python narrate_gemini.py cut <lines.txt> <recording.wav> <Kokoro folder> <work folder>
      finds each sentence. Kokoro reads the same text on the computer, and the two readings are compared
      to know where each sentence starts and ends (see narrate.py).
"""
import base64
import json
import os
import re
import sys
import urllib.error
import urllib.request
import wave

MODEL = "gemini-3.8-flash-tts"
VOICE = os.environ.get("GEMINI_VOICE", "Fola")
STYLE = "Style: Bright, sunny, welcoming morning greeting with a subtle vocal smile and crisp pacing."


def sentences(path):
    return [row.split("\t") for row in open(path, encoding="utf-8").read().splitlines()]


def transcript(rows):
    """One paragraph per scene."""
    scenes = {}
    for name, text in rows:
        scenes.setdefault(name[:2], []).append(text.replace("’", "'"))
    return "\n\n".join(" ".join(s) for s in scenes.values())


def request(rows):
    return {
        "contents": [{"role": "user", "parts": [{"text": "## Transcript:\n" + transcript(rows), "speechMetadata": {"style": STYLE}}]}],
        "generationConfig": {
            "responseModalities": ["audio"],
            "temperature": 1,
            "speech_config": {"voice_config": {"prebuilt_voice_config": {"voice_name": VOICE}}},
        },
    }


def sound(answer):
    """The answer is a list of pieces of sound, 16 bits, one channel."""
    pcm, rate, end = b"", 24000, None
    for piece in answer if isinstance(answer, list) else [answer]:
        for c in piece.get("candidates", []):
            end = c.get("finishReason", end)
            for part in c.get("content", {}).get("parts", []):
                d = part.get("inlineData")
                if not d:
                    continue
                b = base64.b64decode(d["data"])
                if b[:4] == b"RIFF":
                    b = b[b.index(b"data") + 8:]
                m = re.search(r"rate=(\d+)", d.get("mimeType", ""))
                rate = int(m.group(1)) if m else rate
                pcm += b
    return pcm, rate, end


def ask(rows, out):
    key = os.environ.get("GEMINI_API_KEY", "").strip()
    if not key:
        sys.exit("GEMINI_API_KEY is empty.")
    q = urllib.request.Request(
        f"https://generativelanguage.googleapis.com/v1beta/models/{MODEL}:streamGenerateContent",
        json.dumps(request(rows)).encode(), {"Content-Type": "application/json", "x-goog-api-key": key})
    try:
        with urllib.request.urlopen(q, timeout=600) as r:
            answer = json.load(r)
    except urllib.error.HTTPError as e:
        text = e.read().decode(errors="replace")
        try:
            d = json.loads(text)
            text = (d[0] if isinstance(d, list) else d)["error"]["message"]
        except (ValueError, KeyError, IndexError):
            pass
        sys.exit(f"Google refused ({e.code}): {text[:600].replace(key, '***')}")
    except urllib.error.URLError as e:
        sys.exit(f"Google could not be reached: {e.reason}")
    pcm, rate, end = sound(answer)
    if len(pcm) < rate * 2:
        sys.exit(f"No sound in the answer (end: {end}).")
    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm[:len(pcm) // 2 * 2])
    print(f"{out}: {len(pcm) / 2 / rate:.1f} s, end: {end}")


HOP = .03  # seconds between two looks at the sound


def features(x, rate):
    """What an ear would compare: the shape of the spectrum, on a scale close to hearing, without the loudness."""
    import numpy as np
    hop, n = int(rate * HOP), 1024 if rate <= 24000 else 2048
    x = np.pad(x, (n // 2, n // 2))
    frames = np.lib.stride_tricks.sliding_window_view(x, n)[::hop] * np.hanning(n)
    power = np.abs(np.fft.rfft(frames)) ** 2
    mel = np.linspace(2595 * np.log10(1 + 100 / 700), 2595 * np.log10(1 + 7600 / 700), 34)
    edges = 700 * (10 ** (mel / 2595) - 1)
    f = np.fft.rfftfreq(n, 1 / rate)
    bank = np.array([np.clip(np.minimum((f - a) / (b - a), (c - f) / (c - b)), 0, None) for a, b, c in zip(edges, edges[1:], edges[2:])])
    e = np.log(power @ bank.T + 1e-4 * np.percentile(power @ bank.T, 95))
    k = np.arange(32)
    dct = np.cos(np.pi * np.outer(np.arange(0, 14), k + .5) / 32)
    c = e @ dct.T
    c[:, 0] *= .5
    c = (c - c.mean(0)) / (c.std(0) + 1e-9)
    d = np.gradient(c, axis=0)
    return np.hstack([c, d / (d.std(0) + 1e-9) * .6]).astype(np.float32)


def match(a, b):
    """Dynamic time warping: for each instant of a, the same instant in b."""
    import numpy as np
    a = a / np.linalg.norm(a, axis=1, keepdims=True)
    b = b / np.linalg.norm(b, axis=1, keepdims=True)
    n, m = len(a), len(b)
    move = np.zeros((n + m - 1, n), np.int8)
    before, last = np.full(n + 1, np.inf, np.float32), np.full(n + 1, np.inf, np.float32)
    for s in range(n + m - 1):
        lo, hi = max(0, s - m + 1), min(n - 1, s)
        i = np.arange(lo, hi + 1)
        cost = 1 - np.einsum("ij,ij->i", a[i], b[s - i])
        ways = np.stack([before[i] + cost, last[i] + cost * .6, last[i + 1] + cost * .6])  # both, a only, b only
        if s == 0:
            ways[0, 0] = cost[0]
        w = ways.argmin(0)
        now = np.full(n + 1, np.inf, np.float32)
        now[i + 1] = ways[w, np.arange(len(i))] + .02 * (w > 0)
        move[s, i] = w
        before, last = last, now
    where = np.zeros(n)
    i, j = n - 1, m - 1
    while i >= 0 and j >= 0:
        where[i] = j
        w = move[i + j, i]
        i, j = i - (w != 2), j - (w != 1)
    return where


def silences(x, rate):
    """Every quiet moment of at least 90 ms, as (start, end)."""
    import numpy as np
    n = rate // 100
    e = np.sqrt(np.mean(x[:len(x) // n * n].reshape(-1, n) ** 2, 1))
    quiet = np.concatenate([[False], e < np.percentile(e, 95) * .035, [False]])
    edge = np.flatnonzero(quiet[1:] != quiet[:-1]).reshape(-1, 2)
    return [(a / 100, b / 100) for a, b in edge if b - a >= 9]


def borders(x, rate, parts, rate2):
    """parts: the same sentences read by another voice. Returns (start, end) of each sentence in x."""
    import numpy as np
    pause = np.zeros(int(rate2 * .4))
    other, middle, t = [pause], [], .4
    for p in parts:
        other += [p, pause]
        t += len(p) / rate2 + .4
        middle.append(t - .2)
    where = match(features(np.concatenate(other), rate2), features(x, rate))
    gaps = silences(x, rate)
    spoken = [g for g in gaps if g[0] > .01]
    begin = gaps[0][1] if gaps and gaps[0][0] <= .01 else 0.
    out = []
    for i in range(len(parts)):
        if i == len(parts) - 1:
            stop, follow = (gaps[-1][0], None) if gaps and gaps[-1][1] > len(x) / rate - .05 else (len(x) / rate, None)
        else:
            t = where[min(len(where) - 1, int(middle[i] / HOP))] * HOP
            # the longest silence close to that instant
            stop, follow = max(spoken, key=lambda g: min(g[1] - g[0], .8) - .7 * max(0, g[0] - t, t - g[1]) - (9 if g[0] <= begin else 0))
        out.append((begin, stop))
        begin = follow
    return out


def cut(rows, recording, kokoro, work):
    import numpy as np
    here = {"__name__": "narrate"}
    exec(compile(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "narrate.py"), encoding="utf-8").read(), "narrate.py", "exec"), here)
    with wave.open(recording) as w:
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float64) / 32768
    k = here["Kokoro"](os.path.join(kokoro, "kokoro-v1.0.onnx"), os.path.join(kokoro, "voices-v1.0.bin"))
    parts = []
    for _, text in rows:
        p, rate2 = k.create(here["phonemes"](k, text, "en-us"), voice="af_heart", speed=1.0, lang="en-us", is_phonemes=True)
        parts.append(np.asarray(p, dtype=np.float64))
    found = borders(x, rate, parts, rate2)
    ratio = np.array([(b - a) / (len(p) / rate2) for (a, b), p in zip(found, parts)])
    x = here["level"](x, rate)  # one setting for the whole recording, to keep its natural ups and downs
    stops = [0.] + [b for _, b in found]
    starts = [a for a, _ in found] + [len(x) / rate + .6]
    for i, ((name, text), (a, b), r) in enumerate(zip(rows, found, ratio / np.median(ratio))):
        before, after = min(.12, (a - stops[i]) / 3), min(.3, (starts[i + 1] - b) / 2)  # quiet sounds around the words
        s = x[int((a - before) * rate):int((b + after) * rate)].copy()
        n, m = int(rate * (.02 if before > .03 else .002)), int(rate * .02)  # a word right at the start keeps its attack
        s[:n] *= np.linspace(0, 1, n)
        s[-m:] *= np.linspace(1, 0, m)
        here["save"](s, rate, work, name)
        print(f"{name}  {a:7.2f} to {b:7.2f}  {'' if .72 < r < 1.38 else 'CHECK, unusual length '}{r:.2f}  {text}")


if __name__ == "__main__":
    if sys.argv[1] == "ask":
        ask(sentences(sys.argv[2]), sys.argv[3])
    else:
        cut(sentences(sys.argv[2]), *sys.argv[3:6])
