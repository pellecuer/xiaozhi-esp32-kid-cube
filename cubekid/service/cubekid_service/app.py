"""HTTP API of cubekid-service, for the home network only.

POST /events  {device_id, event, button?, uid?}  ->  {say, emotion, leds, sheet?}
GET  /health
"""

from __future__ import annotations

import os
import random
import threading
import time
from dataclasses import asdict
from pathlib import Path
from typing import Callable, Literal

from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field

from . import missions
from .catalog import DEFAULT_CATALOG, Card, load_catalog
from .store import Store

# A card placed then a button pressed within this window count as one request.
PENDING_CARD_SECONDS = 120


class Event(BaseModel):
    device_id: str = Field(min_length=1, max_length=64)
    event: Literal["button", "card"]
    button: Literal["histoire", "jeu", "creer"] | None = None
    uid: str | None = Field(default=None, pattern=r"^[0-9A-Fa-f]{8,20}$")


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


def create_app(
    db_path: Path | str | None = None,
    catalog_path: Path | str = DEFAULT_CATALOG,
    rng: random.Random | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> FastAPI:
    db_path = db_path or os.environ.get("CUBEKID_DB", "cubekid.sqlite3")
    store = Store(db_path)
    catalog = load_catalog(Path(catalog_path))
    pending = PendingCards(clock)
    rng = rng or random.Random()

    app = FastAPI(title="cubekid-service")
    app.state.store = store

    @app.post("/events")
    def post_event(event: Event) -> dict:
        child = store.get_child()
        if event.event == "card":
            if event.uid is None:
                raise HTTPException(422, "uid is required for a card event")
            card_id = store.card_for_uid(event.uid)
            card = catalog.get(card_id) if card_id else None
            if card is not None:
                pending.put(event.device_id, card)
            reply = missions.on_card(card)
        else:
            if event.button is None:
                raise HTTPException(422, "button is required for a button event")
            card = pending.take(event.device_id)
            reply = missions.on_button(event.button, card, child, rng)
        return asdict(reply)

    @app.get("/health")
    def health() -> dict:
        return {"status": "ok", "cards": len(catalog)}

    return app
