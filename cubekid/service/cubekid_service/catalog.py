"""The V1 card catalogue (cubekid/content/cards.json)."""

from __future__ import annotations

import json
import os
from dataclasses import dataclass
from pathlib import Path

# The 30 printed V1 cards first, then the call cards and the cards of the games.
CARD_TYPES = ("nombre", "operation", "saison", "animal", "contact", "marchande", "deguisement", "cuisine")
# How the parent app names each family of cards.
FAMILIES = {
    "nombre": "Nombres",
    "operation": "Opérations",
    "saison": "Saisons",
    "animal": "Animaux",
    "contact": "Cartes contact",
    "marchande": "La marchande",
    "deguisement": "Atelier déguisement",
    "cuisine": "Atelier cuisine",
}
# cubekid/content: next to the package in the repository, or set by CUBEKID_CONTENT (Docker).
CONTENT_DIR = Path(os.environ.get("CUBEKID_CONTENT", Path(__file__).resolve().parents[2] / "content"))
DEFAULT_CATALOG = CONTENT_DIR / "cards.json"


@dataclass(frozen=True)
class Card:
    id: str
    type: str
    value: int | str
    label: str
    no: int | None = None  # number printed on the card, if it has one
    group: str = ""  # sub-family inside a game: "jouet" or "argent", "coiffure", "ingredient"...


def load_catalog(path: Path = DEFAULT_CATALOG) -> dict[str, Card]:
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    cards: dict[str, Card] = {}
    for item in data["cards"]:
        card = Card(id=item["id"], type=item["type"], value=item["value"], label=item["label"],
                    no=item.get("no"), group=item.get("group", ""))
        if card.type not in CARD_TYPES:
            raise ValueError(f"unknown card type {card.type!r} for {card.id}")
        if card.id in cards:
            raise ValueError(f"duplicate card id {card.id}")
        cards[card.id] = card
    return cards
