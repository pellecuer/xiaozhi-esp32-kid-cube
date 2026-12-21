"""Adult guides: one A4 page per game that tells parents and grandparents what the game is for,
what to watch, what to say and what to leave unsaid.

The PDFs are built ahead of time from cubekid/content/adult-guides/source and served as they are.
A guide describes the game, never the child: nothing about the child goes into it.
"""

from __future__ import annotations

import json
import re
from dataclasses import dataclass
from pathlib import Path

from .catalog import CONTENT_DIR

GUIDES_DIR = CONTENT_DIR / "adult-guides"
_ID = re.compile(r"^[a-z][a-z0-9-]{0,39}$")


@dataclass(frozen=True)
class Guide:
    id: str
    title: str
    summary: str
    kinds: tuple[str, ...]
    pdf: Path
    thumbnail: Path


def load_guides(folder: Path = GUIDES_DIR) -> dict[str, Guide]:
    """Guides whose PDF is present, in the order of guides.json. A missing index gives none."""
    index = folder / "guides.json"
    if not index.is_file():
        return {}
    guides = {}
    for entry in json.loads(index.read_text(encoding="utf-8"))["guides"]:
        guide_id = entry["id"]
        if not _ID.match(guide_id) or not (folder / f"{guide_id}.pdf").is_file():
            continue
        guides[guide_id] = Guide(
            id=guide_id,
            title=entry["title"],
            summary=entry.get("summary", ""),
            kinds=tuple(entry.get("kinds", ())),
            pdf=folder / f"{guide_id}.pdf",
            thumbnail=folder / f"{guide_id}.png",
        )
    return guides


def guide_for_kind(guides: dict[str, Guide], kind: str) -> Guide | None:
    """The guide that goes with a child's sheet of this kind, if there is one."""
    return next((g for g in guides.values() if kind in g.kinds), None)
