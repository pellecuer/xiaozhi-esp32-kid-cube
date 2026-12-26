"""Histoire button: an original bedtime story in the evening, a joke during the day.

Stories come from cubekid/content/stories.json, personalised only with what the parent typed
(first name, cuddly toy). A story marked sensitive is told only once the parent validated it.
"""

from __future__ import annotations

import json
import random
import re
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path

from .catalog import CONTENT_DIR, Card
from .missions import Reply
from .store import Child

EVENING_FROM = 18  # hour from which Histoire tells a story instead of a joke
DEFAULT_NAME = "Sam"

FEMININE = {"girafe", "grenouille", "abeille"}
ELIDED = {"elephant", "ours", "abeille"}  # "l'éléphant"; "le hibou" keeps its article


@dataclass(frozen=True)
class Story:
    id: str
    title: str
    text: str
    sensitive: bool
    theme: str
    uses_animal: bool


@lru_cache(maxsize=4)
def load_library(path: Path = CONTENT_DIR / "stories.json") -> tuple[tuple[Story, ...], tuple[str, ...]]:
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    stories = tuple(
        Story(id=s["id"], title=s["title"], text=s["text"], sensitive=bool(s.get("sensitive")),
              theme=s.get("theme", ""), uses_animal=s.get("animal") is not None)
        for s in data["stories"]
    )
    return stories, tuple(data["jokes"])


@lru_cache(maxsize=4)
def load_rhymes(path: Path = CONTENT_DIR / "stories.json") -> tuple[str, ...]:
    """Traditional rhymes (public domain), said in the daytime like the jokes."""
    return tuple(json.loads(Path(path).read_text(encoding="utf-8")).get("rhymes", ()))


def _animal_words(card: Card) -> dict[str, str]:
    feminine = card.value in FEMININE
    if card.value in ELIDED:
        definite = f"l'{card.label}"
    else:
        definite = f"{'la' if feminine else 'le'} {card.label}"
    return {"un_animal": f"{'une' if feminine else 'un'} {card.label}", "l_animal": definite,
            "il": "elle" if feminine else "il", "Il": "Elle" if feminine else "Il"}


def _capitalise_sentences(text: str) -> str:
    return re.sub(r"(^|[.!?]\s+)([a-zà-ÿ])", lambda m: m.group(1) + m.group(2).upper(), text)


def tell(story: Story, child: Child, animal: Card | None) -> str:
    name = child.name or DEFAULT_NAME
    elided = name[:1].lower() in "aeiouyéèêâîôh"
    words = {"prenom": name, "de_prenom": f"d'{name}" if elided else f"de {name}",
             "doudou": child.doudou or "son doudou"}
    if story.uses_animal and animal is not None:
        words.update(_animal_words(animal))
    return _capitalise_sentences(story.text.format(**words))


# Last story and joke told, so that two presses in a row do not repeat the same one.
_last: dict[str, str] = {}


def _pick(kind: str, items: list, key, rng: random.Random):
    fresh = [item for item in items if key(item) != _last.get(kind)] or list(items)
    item = rng.choice(fresh)
    _last[kind] = key(item)
    return item


def histoire(card: Card | None, child: Child, rng: random.Random, hour: int, validated: set[str],
             animals: list[Card]) -> Reply:
    stories, jokes = load_library()
    if hour < EVENING_FROM:
        return Reply(say=_pick("joke", list(jokes) + list(load_rhymes()), str, rng), emotion="happy", leds="calme", long=True)
    allowed = [s for s in stories if not s.sensitive or s.id in validated]
    animal = card if card is not None and card.type == "animal" else None
    if animal is not None:
        story = next(s for s in allowed if s.uses_animal)
    else:
        story = _pick("story", allowed, lambda s: s.id, rng)
        if story.uses_animal:
            animal = rng.choice(animals)
    return Reply(say=tell(story, child, animal), emotion="relaxed", leds="veilleuse", long=True)
