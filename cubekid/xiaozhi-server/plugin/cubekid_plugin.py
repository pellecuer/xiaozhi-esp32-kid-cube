"""CubeKid greffon for xiaozhi-esp32-server.

Adds a handler for the box's {"type": "cubekid", ...} events (buttons and cards). The event goes
to cubekid-service, which picks the mission and prints the sheet; the box then says the short
sentence it gets back. No upstream file is modified: install() registers the handler on
TextMessageHandlerRegistry before the server starts (see start.py).

Upstream code this relies on (check after updating the image):
- core/handle/textMessageHandlerRegistry.py: _register_default_handlers, register_handler
  (keyed by handler.message_type.value)
- core/handle/textHandler/listenMessageHandler.py: the [device_call] path, copied below for TTS
- core/handle/sendAudioHandle.py: send_tts_message(conn, "start") before the audio
- core/providers/tts/base.py: a TTSMessageDTO with ContentType.FILE plays an audio file (the lullaby),
  and conn.last_activity_time is what the idle timeout of the connection reads
- conn.tts.tts_text_queue / tts_one_sentence / store_tts_text, conn.websocket, conn.device_id
- core/providers/llm/openai/openai.py: LLMProvider.response (yields text) and
  response_with_functions (yields (text, tool_calls)), wrapped by the 3-sentence cap
"""

from __future__ import annotations

import asyncio
import json
import os
import re
import time
import uuid
from pathlib import Path
from types import SimpleNamespace
from typing import Any

import httpx

SERVICE_URL = os.environ.get("CUBEKID_SERVICE_URL", "http://cubekid-service:8090/events")
OFFLINE_SENTENCE = "Le service de la maison ne répond pas. Demande à un grand de regarder."
BUTTONS = {"histoire", "jeu", "creer"}
UID = re.compile(r"^[0-9A-Fa-f]{8,20}$")
EMOTIONS = {"neutral", "happy", "thinking", "surprised", "relaxed", "confused"}
MAX_SENTENCES = 3
_SENTENCE_END = re.compile(r"[.!?…](?=\s)")


def sentence_cut(text: str, limit: int = MAX_SENTENCES) -> int | None:
    """Index just after the limit-th sentence end in text, or None if it has fewer.
    A sentence ends with . ! ? or … followed by a space, so "3.5" does not count."""
    for count, match in enumerate(_SENTENCE_END.finditer(text), start=1):
        if count == limit:
            return match.end()
    return None


def cap_sentences(chunks, with_tools: bool, limit: int = MAX_SENTENCES):
    """Passes an LLM stream through, and stops it after `limit` sentences of text."""
    seen = ""
    try:
        for chunk in chunks:
            if isinstance(chunk, dict):  # some providers yield {"content": ...}
                content, tools = chunk.get("content"), None
            elif with_tools:
                content, tools = chunk
            else:
                content, tools = chunk, None
            if not isinstance(content, str) or not content:
                yield chunk
                continue
            cut = sentence_cut(seen + content + " ", limit)
            if cut is None:
                seen += content
                yield chunk
                continue
            kept = content[: max(0, cut - len(seen))].rstrip()
            if kept:
                if isinstance(chunk, dict):
                    yield {**chunk, "content": kept}
                else:
                    yield (kept, tools) if with_tools else kept
            return
    finally:
        close = getattr(chunks, "close", None)
        if close:
            close()


def validate(msg: dict[str, Any]) -> dict[str, str] | None:
    """Keeps only the fields cubekid-service accepts; None if the event is malformed."""
    event = msg.get("event")
    if event == "button" and msg.get("button") in BUTTONS:
        return {"event": "button", "button": msg["button"]}
    if event == "card" and isinstance(msg.get("uid"), str) and UID.match(msg["uid"]):
        return {"event": "card", "uid": msg["uid"].upper()}
    return None


async def ask_service(device_id: str, event: dict[str, str], client: httpx.AsyncClient | None = None) -> dict:
    payload = {"device_id": device_id or "box", **event}
    try:
        if client is None:
            async with httpx.AsyncClient(timeout=30) as own:
                response = await own.post(SERVICE_URL, json=payload)
        else:
            response = await client.post(SERVICE_URL, json=payload)
        response.raise_for_status()
        reply = response.json()
        if not isinstance(reply.get("say"), str) or not reply["say"].strip():
            raise ValueError("empty reply")
        return reply
    except (httpx.HTTPError, ValueError) as error:
        return {"say": OFFLINE_SENTENCE, "emotion": "confused", "leds": "erreur", "error": str(error)}


MUSIC_ID = re.compile(r"^[a-z0-9-]{1,40}(\.(mp3|wav|m4a|ogg))?$")
MUSIC_CACHE = Path(os.environ.get("CUBEKID_MUSIC_CACHE", "/tmp/cubekid-music"))


async def fetch_music(music_id: str, client: httpx.AsyncClient | None = None) -> str | None:
    """Downloads a lullaby from cubekid-service once, and returns the local file to play."""
    if not isinstance(music_id, str) or not MUSIC_ID.match(music_id):
        return None
    path = MUSIC_CACHE / (music_id if "." in music_id else f"{music_id}.wav")
    if path.is_file():
        return str(path)
    url = SERVICE_URL.rsplit("/", 1)[0] + f"/music/{music_id}"
    try:
        if client is None:
            async with httpx.AsyncClient(timeout=30) as own:
                response = await own.get(url)
        else:
            response = await client.get(url)
        response.raise_for_status()
    except httpx.HTTPError:
        return None
    MUSIC_CACHE.mkdir(parents=True, exist_ok=True)
    partial = path.with_suffix(path.suffix + ".part")
    partial.write_bytes(response.content)
    partial.replace(path)
    return str(path)


async def keep_alive_while_speaking(conn, limit: float = 300) -> None:
    """The server closes a connection after a while without anything from the box, and the box
    sends nothing while it plays a story and a lullaby: count the playback as activity."""
    start = time.time()
    await asyncio.sleep(1)
    while getattr(conn, "client_is_speaking", False) and time.time() - start < limit:
        conn.last_activity_time = time.time() * 1000
        await asyncio.sleep(15)


_FULL_STOP = re.compile(r"(?<![.\d])\.(?=\s)")


def for_tts(text: str) -> str:
    """Marks each full stop so the upstream TTS cuts the text there: it cuts on "。" but not on
    ".", so a story would go to the TTS as one long request. The mark is removed with the
    segment's end punctuation, before the text reaches the TTS. "3.5" and "..." are kept."""
    return _FULL_STOP.sub("。", text.strip())


async def speak(conn, text: str, emotion: str, music_file: str | None = None) -> None:
    """Says one fixed sentence, as the upstream [device_call] path does, without the LLM."""
    if emotion not in EMOTIONS:
        emotion = "neutral"
    try:
        await conn.websocket.send(json.dumps(
            {"type": "llm", "text": "🙂", "emotion": emotion, "session_id": conn.session_id}))
    except Exception as error:  # the emotion is cosmetic
        conn.logger.warning(f"cubekid: emotion not sent: {error}")

    from core.providers.tts.dto.dto import ContentType, SentenceType, TTSMessageDTO

    start = time.time()
    while not conn.tts and time.time() - start < 3:
        await asyncio.sleep(0.1)
    if not conn.tts:
        conn.logger.error("cubekid: TTS not ready")
        return
    conn.client_abort = False
    # The box only plays audio in its speaking state, and "tts start" is what puts it there.
    # Upstream sends it from send_stt_message, which a button press never reaches.
    from core.handle.sendAudioHandle import send_tts_message

    await send_tts_message(conn, "start")
    conn.client_is_speaking = True
    conn.sentence_id = uuid.uuid4().hex
    conn.tts.store_tts_text(conn.sentence_id, text)
    conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.FIRST,
                                              content_type=ContentType.ACTION))
    conn.tts.tts_one_sentence(conn, ContentType.TEXT, content_detail=for_tts(text))
    if music_file:
        conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.MIDDLE,
                                                  content_type=ContentType.FILE, content_file=music_file))
    conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.LAST,
                                              content_type=ContentType.ACTION))


_mcp_ids = iter(range(900000, 10**9))


async def call_box_tool(conn, tool: str, arguments: dict[str, Any]) -> None:
    """Calls one of the box's own MCP tools (self.cubekid.*), without waiting for its answer."""
    call = {"jsonrpc": "2.0", "id": next(_mcp_ids), "method": "tools/call",
            "params": {"name": tool, "arguments": arguments}}
    try:
        await conn.websocket.send(json.dumps({"type": "mcp", "payload": call, "session_id": conn.session_id}))
    except Exception as error:
        conn.logger.warning(f"cubekid: {tool} not sent: {error}")


async def show_name(conn, name: str) -> None:
    """Asks the box to show the first name typed in the parent app."""
    await call_box_tool(conn, "self.cubekid.show_name", {"name": name[:60]})


async def set_volume(conn, volume: int) -> None:
    """Gives the box the volume chosen in the parent app, which is also its ceiling."""
    await call_box_tool(conn, "self.cubekid.set_volume", {"volume": max(10, min(100, volume))})


class CubekidMessageHandler:
    # The registry only reads message_type.value, so no upstream enum member is needed.
    message_type = SimpleNamespace(value="cubekid")

    async def handle(self, conn, msg_json: dict[str, Any]) -> None:
        event = validate(msg_json)
        if event is None:
            conn.logger.warning(f"cubekid: ignored malformed event {msg_json!r}")
            return
        conn.last_activity_time = time.time() * 1000
        reply = await ask_service(conn.device_id, event)
        if "error" in reply:
            conn.logger.error(f"cubekid: service error: {reply['error']}")
        elif isinstance(reply.get("name"), str) and reply["name"] != getattr(conn, "cubekid_name", None):
            conn.cubekid_name = reply["name"]
            await show_name(conn, reply["name"])
        volume = reply.get("volume")
        if "error" not in reply and isinstance(volume, int) and volume != getattr(conn, "cubekid_volume", None):
            conn.cubekid_volume = volume
            await set_volume(conn, volume)
        music_file = await fetch_music(reply["music"]) if reply.get("music") else None
        await speak(conn, reply["say"], reply.get("emotion", "neutral"), music_file)
        if reply.get("long") or music_file:
            asyncio.ensure_future(keep_alive_while_speaking(conn))


def install_sentence_cap() -> None:
    from core.providers.llm.openai.openai import LLMProvider

    if getattr(LLMProvider.response, "_cubekid", False):
        return
    response, with_functions = LLMProvider.response, LLMProvider.response_with_functions

    def capped_response(self, *args, **kwargs):
        return cap_sentences(response(self, *args, **kwargs), with_tools=False)

    def capped_with_functions(self, *args, **kwargs):
        return cap_sentences(with_functions(self, *args, **kwargs), with_tools=True)

    capped_response._cubekid = capped_with_functions._cubekid = True
    LLMProvider.response = capped_response
    LLMProvider.response_with_functions = capped_with_functions


def install() -> None:
    install_sentence_cap()
    from core.handle.textMessageHandlerRegistry import TextMessageHandlerRegistry

    original = TextMessageHandlerRegistry._register_default_handlers
    if getattr(original, "_cubekid", False):
        return

    def register(self) -> None:
        original(self)
        self.register_handler(CubekidMessageHandler())

    register._cubekid = True
    TextMessageHandlerRegistry._register_default_handlers = register
