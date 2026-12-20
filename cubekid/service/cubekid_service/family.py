"""Family messages (trial): the child sends a ready-made message with a picture, the family answers.

The child never types and never speaks into it: she picks one of a few ready-made messages on the
screen ("Je t'aime", "J'ai fini !"...), and the Telegram bot writes it in the family group. Nothing
she says or writes goes out, so nothing about her goes to Telegram but the message she chose.

What the child sends goes to the parent's private chat with the bot (CUBEKID_TELEGRAM_TO), so only that
parent sees it; without it, to the family group. Only that chat and the family group set by the parent
(CUBEKID_TELEGRAM_CHAT) can write to the box: every other chat is ignored. An answer is kept in memory only, shown and read aloud once on the box, then deleted; one
that was never read is deleted after a day. A written answer is read with Mistral's text to speech,
with the key the xiaozhi-server already uses (or CUBEKID_MISTRAL_KEY): without it, it is only shown.
A voice message (up to a minute) is played in the family's own voice: Telegram's Opus file is turned
into WAV by ffmpeg on this PC.

The messages carry the child's first name from the parent app ("Emma (via la boîte) : J'ai fini !"),
as the parent asked: they only go to the family group.

Council: ready-made messages with pictures (no keyboard at 6-9, nothing to read to send); no dictation
(the microphone is for the "Parle" button only, and the voice would go out); no "read" ticks, no
counter, no reminder; at the quiet hours an answer still comes, but without a chime.
"""

from __future__ import annotations

import base64
import io
import json
import logging
import os
import subprocess
import threading
import wave
import urllib.error
import urllib.request
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from typing import Callable, Protocol

log = logging.getLogger("cubekid")

PRESETS = {
    "je_taime": "Je t'aime ❤️",
    "fini": "J'ai fini !",
    "rentres": "Tu rentres quand ?",
    "calin": "Je veux un câlin.",
    "faim": "J'ai faim.",
    "bonne_nuit": "Bonne nuit !",
}
PREFIX = "CubeKid : "  # when the parent app has no first name yet
MAX_VOICE_SECONDS = 60
MAX_TEXT = 200  # an answer is cut there: a few lines on the screen
KEEP_SECONDS = 24 * 3600
INBOX_SIZE = 5
SEND_GAP_SECONDS = 20
SEND_PER_HOUR = 12

MISTRAL_SPEECH_URL = "https://api.mistral.ai/v1/audio/speech"


class Bot(Protocol):
    def send(self, text: str) -> bool: ...
    def updates(self, offset: int, timeout: int) -> list[dict]: ...
    def download(self, file_id: str) -> bytes | None: ...


Speak = Callable[[str], "bytes | None"]


@dataclass
class Answer:
    id: int
    sender: str
    text: str
    at: float
    audio: bytes | None = None
    voice_file: str = ""  # a voice message: Telegram's file id


class FamilyMessages:
    def __init__(self, bot: Bot | None, chats: list[str] | str, clock: Callable[[], float], now: Callable[[], datetime],
                 quiet_from: str = "20:30", quiet_until: str = "08:00", speak: Speak | None = None,
                 child_name: Callable[[], str] = lambda: "",
                 to_wav: Callable[[bytes], "bytes | None"] | None = None):
        self._bot, self._clock, self._now = bot, clock, now
        self._chats = {str(c) for c in ([chats] if isinstance(chats, str) else chats) if c}
        self._quiet = (quiet_from, quiet_until)
        self._speak = speak
        self._child_name = child_name
        self._to_wav = to_wav or ogg_to_wav
        self._sent: list[float] = []
        self._inbox: list[Answer] = []
        self._next_id = 1
        self._offset = 0
        self._lock = threading.Lock()

    # ---- the child's ready-made messages ----

    def send(self, preset: str) -> dict:
        if preset not in PRESETS:
            return {"sent": False, "reason": "unknown", "say": "Je ne connais pas ce message."}
        if self._bot is None:
            return {"sent": False, "reason": "not_configured", "say": "Les messages ne sont pas encore réglés."}
        t = self._clock()
        with self._lock:
            self._sent = [s for s in self._sent if t - s < 3600]
            if (self._sent and t - self._sent[-1] < SEND_GAP_SECONDS) or len(self._sent) >= SEND_PER_HOUR:
                return {"sent": False, "reason": "already", "say": "Ton message est parti. Attends un peu."}
            self._sent.append(t)
        name = " ".join(self._child_name().split())[:20]
        prefix = f"{name} (via la boîte) : " if name else PREFIX
        if not self._bot.send(prefix + PRESETS[preset]):
            with self._lock:
                self._sent = [s for s in self._sent if s != t]
            return {"sent": False, "reason": "send_failed", "say": "Le message n'est pas parti. Réessaie plus tard."}
        return {"sent": True, "reason": "ok", "say": "C'est envoyé !"}

    # ---- the family's answers ----

    def receive(self, update: dict) -> None:
        """Keeps a text message from the family group; everything else is dropped."""
        message = update.get("message") or {}
        chat, sender = message.get("chat") or {}, message.get("from") or {}
        if str(chat.get("id")) not in self._chats or sender.get("is_bot"):
            return
        name = " ".join(str(sender.get("first_name", "")).split())[:20] or "Quelqu'un"
        voice = message.get("voice") or message.get("audio") or {}
        if voice.get("file_id"):
            if int(voice.get("duration", 0)) > MAX_VOICE_SECONDS:
                return
            self._keep(Answer(0, name, "", self._clock(), voice_file=str(voice["file_id"])))
            return
        text = message.get("text")
        if not isinstance(text, str):
            return
        text = " ".join(text.split())
        if not text or text.startswith("/"):
            return
        if len(text) > MAX_TEXT:
            text = text[:MAX_TEXT - 1].rstrip() + "…"
        self._keep(Answer(0, name, text, self._clock()))

    def _keep(self, answer: Answer) -> None:
        with self._lock:
            answer.id = self._next_id
            self._next_id += 1
            self._inbox.append(answer)
            del self._inbox[:-INBOX_SIZE]

    def poll_once(self, timeout: int = 25) -> None:
        if self._bot is None:
            return
        for update in self._bot.updates(self._offset, timeout):
            self._offset = max(self._offset, int(update.get("update_id", 0)) + 1)
            self.receive(update)

    def next(self) -> dict | None:
        t = self._clock()
        with self._lock:
            self._inbox = [a for a in self._inbox if t - a.at < KEEP_SECONDS]
            if not self._inbox:
                return None
            a = self._inbox[0]
            more = len(self._inbox) > 1  # another answer waits: the box offers "Suivant", never a count
        hour = self._now().strftime("%H:%M")
        quiet = hour >= self._quiet[0] or hour < self._quiet[1]
        if a.voice_file:
            return {"id": a.id, "sender": a.sender, "text": "", "kind": "voice", "quiet": quiet, "voice": True,
                    "more": more}
        return {"id": a.id, "sender": a.sender, "text": a.text, "kind": "text", "quiet": quiet,
                "voice": self._speak is not None, "more": more}

    def audio(self, answer_id: int) -> bytes | None:
        with self._lock:
            a = next((a for a in self._inbox if a.id == answer_id), None)
        if a is None:
            return None
        if a.audio is None and a.voice_file and self._bot is not None:
            ogg = self._bot.download(a.voice_file)
            a.audio = self._to_wav(ogg) if ogg else None
        elif a.audio is None and not a.voice_file and self._speak is not None:
            a.audio = self._speak(f"Message de {a.sender}. {a.text}")
        return a.audio

    def done(self, answer_id: int) -> None:
        with self._lock:
            self._inbox = [a for a in self._inbox if a.id != answer_id]

    def start_polling(self) -> None:
        if self._bot is None:
            return

        def run():
            while True:
                try:
                    self.poll_once()
                except Exception as error:  # keep listening; never log the token
                    log.warning("telegram polling failed: %s", type(error).__name__)
                    threading.Event().wait(10)

        threading.Thread(target=run, name="telegram-family", daemon=True).start()


def ogg_to_wav(ogg: bytes) -> bytes | None:
    """Telegram's voice message (Ogg Opus) as 16 kHz mono WAV, which the box plays as it is.

    ffmpeg writes raw samples and the WAV header is made here: a WAV that ffmpeg writes to a pipe has
    no sizes (0xFFFFFFFF) and a LIST chunk, which the box's player (M5Unified playWav) refuses."""
    try:
        done = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", "pipe:0", "-t", str(MAX_VOICE_SECONDS),
                               "-ac", "1", "-ar", "16000", "-f", "s16le", "pipe:1"],
                              input=ogg, capture_output=True, timeout=30, check=False)
    except (OSError, subprocess.SubprocessError) as error:
        log.warning("voice message not converted: %s", type(error).__name__)
        return None
    if done.returncode != 0 or len(done.stdout) < 2:
        return None
    out = io.BytesIO()
    with wave.open(out, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(16000)
        wav.writeframes(done.stdout[: len(done.stdout) // 2 * 2])
    return out.getvalue()


class MistralSpeech:
    """Mistral text to speech (WAV), the same voice as the box when voice_id is given."""

    def __init__(self, api_key: str, voice_id: str = "", model: str = "voxtral-mini-tts-latest", timeout: float = 20):
        self._key, self._voice, self._model, self._timeout = api_key, voice_id, model, timeout

    def __call__(self, text: str) -> bytes | None:
        data = {"model": self._model, "input": text, "response_format": "wav"}
        if self._voice:
            data["voice_id"] = self._voice
        request = urllib.request.Request(MISTRAL_SPEECH_URL, data=json.dumps(data).encode(), method="POST",
                                         headers={"Authorization": f"Bearer {self._key}",
                                                  "Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=self._timeout) as answer:
                return base64.b64decode(json.load(answer)["audio_data"])
        except urllib.error.HTTPError as error:
            log.warning("mistral speech refused: HTTP %s", error.code)
        except (OSError, ValueError, KeyError) as error:
            log.warning("mistral speech failed: %s", type(error).__name__)
        return None


def mistral_from_xiaozhi_config(path: Path) -> tuple[str, str]:
    """Reads api_key and voice_id of the MistralTTS block of the xiaozhi-server config, without a YAML
    library: the block is written by us (see xiaozhi-server/data/.config.example.yaml)."""
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return "", ""
    key = voice = ""
    inside = False
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("MistralTTS:"):
            inside = True
            continue
        if inside and line and not line.startswith("    "):
            break
        if inside and ":" in stripped:
            name, value = (part.strip() for part in stripped.split(":", 1))
            value = value.split(" #")[0].strip().strip('"').strip("'")
            if name == "api_key":
                key = value
            elif name == "voice_id":
                voice = value
    if key.startswith("<"):
        key = ""
    if voice.startswith("<"):
        voice = ""
    return key, voice


def speech_from_env() -> Speak | None:
    key, voice = os.environ.get("CUBEKID_MISTRAL_KEY", ""), os.environ.get("CUBEKID_MISTRAL_VOICE", "")
    if not key:
        key, voice2 = mistral_from_xiaozhi_config(Path(os.environ.get("CUBEKID_XIAOZHI_CONFIG",
                                                                      "/xiaozhi-data/.config.yaml")))
        voice = voice or voice2
    return MistralSpeech(key, voice) if key else None
