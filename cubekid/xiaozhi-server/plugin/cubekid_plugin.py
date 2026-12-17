"""CubeKid greffon for xiaozhi-esp32-server.

Adds a handler for the box's {"type": "cubekid", ...} events (buttons and cards). The event goes
to cubekid-service, which picks the mission and prints the sheet; the box then says the short
sentence it gets back. No upstream file is modified: install() registers the handler on
TextMessageHandlerRegistry before the server starts (see start.py).

Upstream code this relies on (check after updating the image):
- core/handle/textMessageHandlerRegistry.py: _register_default_handlers, register_handler
  (keyed by handler.message_type.value)
- core/handle/textHandler/listenMessageHandler.py: the [device_call] path, copied below for TTS
- conn.tts.tts_text_queue / tts_one_sentence / store_tts_text, conn.websocket, conn.device_id
"""

from __future__ import annotations

import asyncio
import json
import os
import re
import time
import uuid
from types import SimpleNamespace
from typing import Any

import httpx

SERVICE_URL = os.environ.get("CUBEKID_SERVICE_URL", "http://cubekid-service:8090/events")
OFFLINE_SENTENCE = "Le service de la maison ne répond pas. Demande à un grand de regarder."
BUTTONS = {"histoire", "jeu", "creer"}
UID = re.compile(r"^[0-9A-Fa-f]{8,20}$")
EMOTIONS = {"neutral", "happy", "thinking", "surprised", "relaxed", "confused"}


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


async def speak(conn, text: str, emotion: str) -> None:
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
    conn.sentence_id = uuid.uuid4().hex
    conn.tts.store_tts_text(conn.sentence_id, text)
    conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.FIRST,
                                              content_type=ContentType.ACTION))
    conn.tts.tts_one_sentence(conn, ContentType.TEXT, content_detail=text)
    conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.LAST,
                                              content_type=ContentType.ACTION))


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
        await speak(conn, reply["say"], reply.get("emotion", "neutral"))


def install() -> None:
    from core.handle.textMessageHandlerRegistry import TextMessageHandlerRegistry

    original = TextMessageHandlerRegistry._register_default_handlers
    if getattr(original, "_cubekid", False):
        return

    def register(self) -> None:
        original(self)
        self.register_handler(CubekidMessageHandler())

    register._cubekid = True
    TextMessageHandlerRegistry._register_default_handlers = register
