"""Lullabies played after the evening story.

Two sources:
- built-in tunes, all traditional and in the public domain, synthesised here note by note as a
  music box: no recording is copied, so there is no rights question;
- recordings the parent adds in the parent app (their own voice, a song they wrote or one in the
  public domain), stored in the data folder. When there are some, they are played instead.

The box has no song text to say: the server plays the audio file after the story.
"""

from __future__ import annotations

import array
import io
import math
import random
import re
import secrets
import wave
from dataclasses import dataclass
from functools import lru_cache

SAMPLE_RATE = 16000
NOTE_INDEX = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


@dataclass(frozen=True)
class Tune:
    id: str
    title: str
    bpm: int
    notes: str  # "C5 C5 C5 D5 E5:2 …": pitch and length in beats (1 by default)
    repeat: int = 1


_CLAIR_A = "C5 C5 C5 D5 E5:2 D5:2 C5 E5 D5 D5 C5:4"
_CLAIR_B = "D5 D5 D5 D5 A4:2 A4:2 D5 C5 B4 A4 G4:4"
_MAMAN_A = "C5 C5 G5 G5 A5 A5 G5:2 F5 F5 E5 E5 D5 D5 C5:2"
_MAMAN_B = "G5 G5 F5 F5 E5 E5 D5:2"
_JACQUES = ("C5 D5 E5 C5 C5 D5 E5 C5 E5 F5 G5:2 E5 F5 G5:2 "
            "G5:0.5 A5:0.5 G5:0.5 F5:0.5 E5 C5 G5:0.5 A5:0.5 G5:0.5 F5:0.5 E5 C5 "
            "C5 G4 C5:2 C5 G4 C5:2")

TUNES = {
    tune.id: tune
    for tune in (
        Tune("clair-de-la-lune", "Au clair de la lune", 66, " ".join((_CLAIR_A, _CLAIR_A, _CLAIR_B, _CLAIR_A))),
        Tune("dirai-je-maman", "Ah ! vous dirai-je, maman", 60,
             " ".join((_MAMAN_A, _MAMAN_B, _MAMAN_B, _MAMAN_A))),
        Tune("frere-jacques", "Frère Jacques", 72, _JACQUES, repeat=2),
    )
}

_NOTE = re.compile(r"^([A-G])(#?)(\d)(?::([\d.]+))?$")


def parse(notes: str) -> list[tuple[int, float]]:
    """"C5:2" -> (MIDI number 72, 2 beats)."""
    parsed = []
    for token in notes.split():
        match = _NOTE.match(token)
        if not match:
            raise ValueError(f"bad note {token!r}")
        name, sharp, octave, beats = match.groups()
        midi = 12 * (int(octave) + 1) + NOTE_INDEX[name] + (1 if sharp else 0)
        parsed.append((midi, float(beats or 1)))
    return parsed


@lru_cache(maxsize=64)
def _pluck(midi: int) -> array.array:
    """One music-box note: a soft attack, a few bell-like partials and a long decay."""
    freq = 440.0 * 2 ** ((midi - 69) / 12)
    length = int(2.6 * SAMPLE_RATE)
    partials = ((1.0, 1.0, 1.0), (2.0, 0.28, 1.8), (3.0, 0.08, 2.6), (4.16, 0.05, 3.5))
    out = array.array("f", bytes(4 * length))
    for i in range(length):
        t = i / SAMPLE_RATE
        attack = min(1.0, t / 0.004)
        value = 0.0
        for ratio, gain, speed in partials:
            value += gain * math.exp(-t * speed / 0.75) * math.sin(2 * math.pi * freq * ratio * t)
        out[i] = attack * value
    return out


def render(tune: Tune) -> bytes:
    """The tune as a mono 16-bit WAV file."""
    beat = 60.0 / tune.bpm
    notes = parse(tune.notes)
    total_beats = sum(beats for _, beats in notes) * tune.repeat
    mix = array.array("f", bytes(4 * int((total_beats * beat + 3.0) * SAMPLE_RATE)))
    position = 0.0
    for turn in range(tune.repeat):
        gain = 1.0 if turn == 0 else 0.75  # the second time softer, to fall asleep
        for midi, beats in notes:
            start = int(position * beat * SAMPLE_RATE)
            layers = [(midi, gain)]
            if abs(position % 4) < 1e-6:  # a low octave on the first beat of each bar, for warmth
                layers.append((midi - 12, 0.35 * gain))
            for pitch, level in layers:
                for i, sample in enumerate(_pluck(pitch)):
                    mix[start + i] += level * sample
            position += beats
    peak = max(1e-9, max(abs(s) for s in mix))
    scale = 0.7 * 32767 / peak
    pcm = array.array("h", (int(s * scale) for s in mix))
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(pcm.tobytes())
    return buffer.getvalue()


@lru_cache(maxsize=len(TUNES))
def builtin_wav(tune_id: str) -> bytes:
    return render(TUNES[tune_id])


# --- Parent recordings ----------------------------------------------------------------------

AUDIO_TYPES = {".mp3": "audio/mpeg", ".wav": "audio/wav", ".m4a": "audio/mp4", ".ogg": "audio/ogg"}
MAX_RECORDING_BYTES = 15 * 1024 * 1024
_RECORDING_ID = re.compile(r"^parent-[0-9a-f]{12}\.(mp3|wav|m4a|ogg)$")


def is_recording_id(music_id: str) -> bool:
    return bool(_RECORDING_ID.match(music_id))


def new_recording_id(suffix: str) -> str:
    return f"parent-{secrets.token_hex(6)}{suffix}"


# The last lullaby played, so that two evenings in a row do not start with the same one.
_last: dict[str, str] = {}


def pick(recording_ids: list[str], rng: random.Random) -> str:
    """The parent's recordings when there are some, else the built-in tunes."""
    choices = sorted(recording_ids) or sorted(TUNES)
    fresh = [c for c in choices if c != _last.get("music")] or choices
    choice = rng.choice(fresh)
    _last["music"] = choice
    return choice
