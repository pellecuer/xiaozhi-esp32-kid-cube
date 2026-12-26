"""HTTP API of cubekid-service, for the home network only.

POST /events  {device_id, event, button?, uid?}  ->  {say, emotion, leds, sheet, music, print_job_id}
GET  /music/{id}  a lullaby (built-in or recorded by the parent), fetched by the greffon
POST /call    {device_id, kind: appel|besoin, who: papa|maman}  ->  {sent, reason, say}  (see alerts.py)
POST /family/send          {device_id, preset}  ->  {sent, reason, say}  (see family.py, trial)
GET  /family/next          the oldest answer of the family group, or {"id": 0}
GET  /family/{id}/audio    that answer read aloud (WAV), when a voice is set up
POST /family/{id}/done     the answer was shown: it is deleted
GET  /health        {"status":"ok","service":"cubekid"}: the box finds the PC by asking it on the network
GET  /box/wifi      the parent's Wi-Fi networks for the box (see parent.py)
GET  /parent   parent app (see parent.py)
"""

from __future__ import annotations

import os
import random
import threading
import logging
import time
from dataclasses import asdict, replace
from datetime import datetime
from pathlib import Path
from typing import Callable, Literal

from fastapi import FastAPI, HTTPException
from fastapi.responses import FileResponse, PlainTextResponse, Response
from pydantic import BaseModel, Field

from . import missions, music
from .alerts import Alerts, Contact, Rules, SmsSender, maman_from_env, sender_from_env, telegram_from_env
from .family import PRESETS, Bot, FamilyMessages, Speak, speech_from_env
from .catalog import DEFAULT_CATALOG, Card, load_catalog
from .guides import Guide, guide_for_kind, load_guides
from .parent import ParentState, make_router
from .printing import CupsPrinter, FolderPrinter, Printer, PrintError
from .render import sheet_pdf
from .stories import EVENING_FROM
from .store import Store

log = logging.getLogger("cubekid")

# A card placed then a button pressed within this window count as one request.
PENDING_CARD_SECONDS = 120


class Event(BaseModel):
    device_id: str = Field(min_length=1, max_length=64)
    event: Literal["button", "card"]
    button: Literal["histoire", "jeu", "creer"] | None = None
    uid: str | None = Field(default=None, pattern=r"^[0-9A-Fa-f]{8,20}$")


class Call(BaseModel):
    device_id: str = Field(min_length=1, max_length=64)
    kind: Literal["appel", "besoin"]
    who: Literal["papa", "maman"] = "papa"


class FamilySend(BaseModel):
    device_id: str = Field(min_length=1, max_length=64)
    preset: str = Field(min_length=1, max_length=32)


class PendingCards:
    """Last card placed on each box, kept in memory only and dropped after use or timeout."""

    def __init__(self, clock: Callable[[], float]):
        self._clock = clock
        self._cards: dict[str, tuple[Card, float]] = {}
        self._lock = threading.Lock()

    def put(self, device_id: str, card: Card) -> None:
        with self._lock:
            self._cards[device_id] = (card, self._clock())

    def take(self, device_id: str) -> Card | None:
        with self._lock:
            entry = self._cards.pop(device_id, None)
        if entry is None or self._clock() - entry[1] > PENDING_CARD_SECONDS:
            return None
        return entry[0]


def default_printer() -> Printer:
    queue = os.environ.get("CUBEKID_PRINTER_QUEUE")
    if queue:
        return CupsPrinter(queue)
    return FolderPrinter(os.environ.get("CUBEKID_PRINT_FOLDER", "prints"))


def deliver(reply: missions.Reply, store: Store, printer: Printer, now: datetime,
            render: Callable[..., bytes] = sheet_pdf, guides: dict[str, Guide] | None = None) -> dict:
    """Prints the reply's sheet if the parent's quota and hours allow it."""
    if reply.sheet is None:
        return {**asdict(reply), "print_job_id": None}
    hour = now.strftime("%H:%M")
    if not store.get_setting("print_from") <= hour < store.get_setting("print_until"):
        return {**asdict(missions.OUT_OF_HOURS), "print_job_id": None}
    day = now.strftime("%Y-%m-%d")
    if store.prints_on(day) >= int(store.get_setting("prints_per_day")):
        return {**asdict(missions.QUOTA_REACHED), "print_job_id": None}
    try:
        job_id = printer.print_pdf(render(reply.sheet, store.get_child().name), reply.sheet.title)
    except PrintError as error:
        log.warning("print failed: %s", error)
        return {**asdict(missions.PRINT_FAILED), "print_job_id": None}
    store.log_print(day, reply.sheet.kind)
    guide = guide_for_kind(guides or {}, reply.sheet.kind)
    if guide is not None and store.get_setting("guide_with_sheet") == "1":
        try:  # the adult's page, right after the child's: not counted in the child's prints
            printer.print_pdf(guide.pdf.read_bytes(), f"Fiche adulte - {guide.title}")
        except PrintError as error:
            log.warning("adult guide print failed: %s", error)
    return {**asdict(reply), "print_job_id": job_id}


def create_app(
    db_path: Path | str | None = None,
    catalog_path: Path | str = DEFAULT_CATALOG,
    rng: random.Random | None = None,
    clock: Callable[[], float] = time.monotonic,
    printer: Printer | None = None,
    now: Callable[[], datetime] = datetime.now,
    render: Callable[..., bytes] = sheet_pdf,
    music_dir: Path | str | None = None,
    sms: SmsSender | None = None,
    call_rules: Rules | None = None,
    maman: Contact | None = None,
    family_bot: Bot | None = None,
    family_chat: list[str] | str = "",
    speak: Speak | None = None,
    family_polling: bool = True,
    to_wav: Callable[[bytes], bytes | None] | None = None,
) -> FastAPI:
    db_path = db_path or os.environ.get("CUBEKID_DB", "cubekid.sqlite3")
    music_dir = Path(music_dir or os.environ.get("CUBEKID_MUSIC", Path(db_path).parent / "music"))
    store = Store(db_path)
    catalog = load_catalog(Path(catalog_path))
    pending = PendingCards(clock)
    animals = [c for c in catalog.values() if c.type == "animal"]
    rng = rng or random.Random()
    printer = printer or default_printer()

    parent = ParentState(clock)
    app = FastAPI(title="cubekid-service", docs_url=None, redoc_url=None, openapi_url=None)
    app.state.store = store
    app.state.parent = parent
    guides = load_guides()
    app.include_router(make_router(store, catalog, parent, music_dir, printer, guides))

    @app.post("/events")
    def post_event(event: Event) -> dict:
        child = store.get_child()
        if event.event == "card":
            if event.uid is None:
                raise HTTPException(422, "uid is required for a card event")
            parent.last_uid = event.uid.upper()  # offered in the parent app to register the card
            card_id = store.card_for_uid(event.uid)
            card = catalog.get(card_id) if card_id else None
            if card is not None:
                pending.put(event.device_id, card)
            reply = missions.on_card(card)
        else:
            if event.button is None:
                raise HTTPException(422, "button is required for a button event")
            card = pending.take(event.device_id)
            moment = now()
            reply = missions.on_button(event.button, card, child, rng, hour=moment.hour,
                                       validated=store.validated_stories(), animals=animals,
                                       month=moment.month, shops_printed=store.prints_of("boutique"))
            if event.button == "histoire" and moment.hour >= EVENING_FROM:
                # The evening ritual: the story, then a lullaby, then silence.
                reply = replace(reply, music=music.pick([r for r, _ in store.recordings()], rng))
        response = deliver(reply, store, printer, now(), render, guides)
        response["name"] = child.name  # shown on the box's screen by the greffon
        response["volume"] = int(store.get_setting("max_volume"))  # set on the box by the greffon
        return response

    @app.get("/music/{music_id}")
    def get_music(music_id: str):
        if music_id in music.TUNES:
            return Response(music.builtin_wav(music_id), media_type="audio/wav")
        path = music_dir / music_id
        if music.is_recording_id(music_id) and path.is_file():
            return FileResponse(path, media_type=music.AUDIO_TYPES[path.suffix])
        raise HTTPException(404, "unknown music")

    papa_sender = sms if sms is not None else sender_from_env(lambda: store.get_setting("alert_channel"))
    alerts = Alerts(papa_sender, call_rules or Rules.from_env(), clock, now,
                    contact=os.environ.get("CUBEKID_CONTACT_NAME", "papa"),
                    others={"maman": maman if maman is not None else maman_from_env()})

    @app.post("/call")
    def post_call(call: Call) -> dict:
        return alerts.call(call.kind, call.who)

    if family_bot is None:
        family_bot, family_chat = telegram_from_env()
    if speak is None:
        speak = speech_from_env()
    rules = call_rules or Rules.from_env()
    family = FamilyMessages(family_bot, family_chat, clock, now, quiet_from=rules.call_until,
                            quiet_until=rules.call_from, speak=speak, child_name=lambda: store.get_child().name,
                            to_wav=to_wav)
    app.state.family = family
    if family_polling:
        family.start_polling()

    @app.post("/family/send")
    def family_send(message: FamilySend) -> dict:
        return family.send(message.preset)

    @app.get("/family/presets")
    def family_presets() -> dict:
        return PRESETS

    @app.get("/family/next")
    def family_next() -> dict:
        return family.next() or {"id": 0}

    @app.get("/family/{answer_id}/audio")
    def family_audio(answer_id: int):
        audio = family.audio(answer_id)
        if audio is None:
            raise HTTPException(404, "no voice for this answer")
        return Response(audio, media_type="audio/wav")

    @app.post("/family/{answer_id}/done")
    def family_done(answer_id: int) -> dict:
        family.done(answer_id)
        return {"ok": True}

    @app.get("/health")
    def health() -> dict:
        return {"status": "ok", "service": "cubekid", "cards": len(catalog)}  # the box looks for "cubekid"

    @app.get("/box/wifi", response_class=PlainTextResponse)
    def box_wifi() -> str:
        """The parent's Wi-Fi networks, one "ssid<TAB>password" per line, for the box to remember.
        Served on the home network only, like the rest of this service."""
        return "".join(f"{ssid}\t{password}\n" for ssid, password, _ in store.wifi_networks())

    return app
