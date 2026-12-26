"""Deterministic mission engine for the V1 maths missions.

Rules only: button x card x level picks the activity. The LLM never decides the mission.
Product rules enforced here and checked by the tests:
- the box says at most 3 short sentences, then stays quiet;
- no score, grade, timer, record or comparison, on the sheet or in the sentence;
- the sheet asks for real objects to handle, not screen time;
- every sheet carries its own control of error (Montessori): the child can tell alone whether it is
  right, with no answer to read or to fold away.
"""

from __future__ import annotations

import random
from dataclasses import dataclass, field

from .catalog import Card
from .store import Child

EMOTIONS = ("neutral", "happy", "thinking", "surprised", "relaxed", "confused")
LED_PATTERNS = ("off", "calme", "mission", "impression", "erreur", "veilleuse")

OBJECTS_HINT = "Prends des petits objets pour t'aider : Lego, pâtes, billes ou bouchons."
SHEET_FOOTER = "Si tu veux, montre-la à quelqu'un."


@dataclass(frozen=True)
class Block:
    """A part of a sheet. kind: "key" (number -> letter grid), "word" (letter boxes),
    "labels" (price tags to cut out), "list" (numbered lines)."""

    kind: str
    title: str
    entries: tuple[str, ...]


@dataclass(frozen=True)
class Sheet:
    """What to print. render.py turns it into an A4 PDF."""

    kind: str
    title: str
    intro: str
    items: tuple[str, ...]
    footer: str = SHEET_FOOTER
    blocks: tuple[Block, ...] = ()
    # Per item, both optional (empty, or one entry per item):
    checks: tuple[str, ...] = ()  # how to check it alone, e.g. "Vérifie : ton résultat + 4 doit redonner 9."
    rounds: tuple[str, ...] = ()  # CP: groups of rounds to colour or cross out, e.g. "3|4"


@dataclass(frozen=True)
class Reply:
    say: str
    emotion: str = "neutral"
    leds: str = "calme"
    sheet: Sheet | None = None
    long: bool = False  # a story or a joke: exempt from the 3-sentence cap, never a question to answer
    music: str | None = None  # a lullaby the server plays after `say` (see music.py)


# Said instead of the mission sentence when nothing is printed.
QUOTA_REACHED = Reply(say="Plus de fiche pour aujourd'hui. Tu peux continuer avec tes objets.",
                      emotion="relaxed")
OUT_OF_HOURS = Reply(say="Pas de fiche à cette heure-ci. On en imprimera une plus tard.", emotion="relaxed")
PRINT_FAILED = Reply(say="L'imprimante ne répond pas. Demande à un grand de regarder.",
                     emotion="confused", leds="erreur")


@dataclass
class Problem:
    a: int
    op: str
    b: int
    text: str = field(default="")


def _with_name(child: Child, sentence: str) -> str:
    return f"{child.name}, {sentence[0].lower()}{sentence[1:]}" if child.name else sentence


# --- Operations -----------------------------------------------------------------------------

_PROBLEM_COUNT = {"CP": 5, "CE1": 6, "CE2": 8}


def _draw(op: str, level: str, rng: random.Random) -> tuple[int, int]:
    if op == "+":
        if level == "CP":
            a = rng.randint(1, 9)
            return a, rng.randint(1, 10 - a)
        if level == "CE1":
            a = rng.randint(10, 89)
            return a, rng.randint(1, 99 - a)
        a = rng.randint(100, 899)
        return a, rng.randint(10, 999 - a)
    if op == "-":
        if level == "CP":
            a = rng.randint(2, 10)
            return a, rng.randint(1, a - 1)
        if level == "CE1":
            a = rng.randint(20, 99)
            return a, rng.randint(1, a - 1)
        a = rng.randint(100, 999)
        return a, rng.randint(10, a - 1)
    # "x": CP has no times tables yet, so it becomes groups of objects (repeated addition).
    if level == "CP":
        return rng.randint(2, 5), rng.randint(1, 2)
    if level == "CE1":
        return rng.randint(1, 10), rng.randint(2, 5)
    return rng.randint(2, 10), rng.randint(2, 9)


SIGNS = {"+": "+", "-": "−", "x": "×"}


def rounds_for(a: int, op: str, b: int) -> str:
    """Rounds drawn next to a CP calculation: two groups to add, one group to cross out from,
    or `a` heaps of `b`."""
    if op == "+":
        return f"{a}|{b}"
    if op == "-":
        return str(a)
    return "|".join([str(b)] * a)


def check_for(a: int, op: str, b: int) -> str:
    """The inverse operation, so the child can tell alone whether the result is right."""
    if op == "+":
        return f"Vérifie : ton résultat − {b} doit redonner {a}."
    if op == "-":
        return f"Vérifie : ton résultat + {b} doit redonner {a}."
    if a == b:
        return f"Vérifie : {a} × {b - 1} + {a} doit donner le même nombre."
    return f"Vérifie : {b} × {a} doit donner le même nombre."


ROUNDS_HINT = {
    "+": "Pour vérifier, colorie les ronds et compte-les tous.",
    "-": "Pour vérifier, barre les ronds que tu enlèves et compte ceux qui restent.",
    "x": "Pour vérifier, colorie chaque tas de ronds et compte-les tous.",
}
CHECK_HINT = "Sous chaque calcul, une ligne te dit comment savoir sans aide si c'est juste."


def make_problems(op: str, level: str, rng: random.Random) -> list[Problem]:
    if op not in ("+", "-", "x"):
        raise ValueError(f"unknown operation {op!r}")
    problems: list[Problem] = []
    seen: set[tuple[int, int]] = set()
    count = _PROBLEM_COUNT[level]
    for _ in range(200):
        if len(problems) == count:
            break
        a, b = _draw(op, level, rng)
        if (a, b) in seen:
            continue
        seen.add((a, b))
        if op == "x" and level == "CP":
            text = f"{a} tas de {b} objets : ____ objets en tout"
        else:
            sign = SIGNS[op]
            text = f"{a} {sign} {b} = ____"
        problems.append(Problem(a, op, b, text))
    return problems


def operation_mission(op: str, child: Child, rng: random.Random) -> Reply:
    problems = make_problems(op, child.level, rng)
    name = {"+": "additions", "-": "soustractions", "x": "multiplications"}[op]
    if op == "x" and child.level == "CP":
        name = "tas d'objets"
    cp = child.level == "CP"
    sheet = Sheet(
        kind="calcul",
        title=f"Mission {name}",
        intro=f"{OBJECTS_HINT} {ROUNDS_HINT[op] if cp else CHECK_HINT}",
        items=tuple(p.text for p in problems),
        checks=() if cp else tuple(check_for(p.a, op, p.b) for p in problems),
        rounds=tuple(rounds_for(p.a, op, p.b) for p in problems) if cp else (),
    )
    say = _with_name(child, f"Ta mission {name} s'imprime. Prends des objets pour t'aider.")
    return Reply(say=say, emotion="happy", leds="impression", sheet=sheet)


# --- Counting with a number card ----------------------------------------------------------


def counting_mission(n: int, child: Child) -> Reply:
    if child.level == "CP":
        sheet = Sheet(
            kind="compter",
            title=f"Chasse aux {n} objets",
            intro=f"Va chercher {n} objets dans la maison. Coche une case pour chaque objet.",
            items=tuple("☐" for _ in range(n)),
        )
    elif child.level == "CE1":
        sheet = Sheet(
            kind="compter",
            title=f"Les {n} objets en deux tas",
            intro=f"Va chercher {n} objets, puis range-les en deux tas. "
                  f"Pour vérifier, remets tout ensemble et recompte : tu dois retrouver {n}.",
            items=(
                "Premier tas : ____ objets",
                "Deuxième tas : ____ objets",
                f"____ + ____ = {n}",
                f"Une autre façon de ranger : ____ + ____ = {n}",
            ),
        )
    else:
        sheet = Sheet(
            kind="compter",
            title=f"Les {n} objets en groupes",
            intro=f"Va chercher {n} objets, puis fais des groupes. "
                  f"Pour vérifier, remets tout ensemble et recompte : tu dois retrouver {n}.",
            items=(
                "Groupes de 2 : ____ groupes, il reste ____ objet(s)",
                "Groupes de 3 : ____ groupes, il reste ____ objet(s)",
                f"Et avec {n * 10} objets, combien de groupes de 10 ? ____",
            ),
        )
    say = _with_name(child, f"Va chercher {n} objets dans la maison. Ta fiche s'imprime.")
    return Reply(say=say, emotion="happy", leds="impression", sheet=sheet)


# --- Events -------------------------------------------------------------------------------


def on_card(card: Card | None) -> Reply:
    """A card was placed alone: acknowledge it, then wait for a button."""
    if card is None:
        return Reply(say="Je ne connais pas encore cette carte. Demande à un grand de l'ajouter.",
                     emotion="confused")
    if card.type == "nombre":
        return Reply(say=f"Carte {card.label}. Appuie sur Jeu pour ta mission.")
    if card.type == "operation":
        return Reply(say=f"Carte {card.label}. Appuie sur Jeu pour ta mission de calcul.")
    if card.type in ("animal", "saison"):
        return Reply(say=f"Carte {card.label}. Elle servira bientôt pour les histoires et les coloriages.")
    return Reply(say=f"Carte {card.label}.")  # call cards and game cards: their game answers, not the missions


def on_button(button: str, card: Card | None, child: Child, rng: random.Random, hour: int = 12,
              validated: set[str] | None = None, animals: list[Card] | None = None,
              month: int = 1, shops_printed: int = 0) -> Reply:
    """A button was pressed, maybe after a card was placed."""
    if button == "histoire":
        from .stories import histoire

        return histoire(card, child, rng, hour, validated or set(), animals or [])
    if button == "creer":
        from .creations import creer  # creations builds on this module

        return creer(card, child, rng, month)
    if button != "jeu":
        raise ValueError(f"unknown button {button!r}")
    if card is not None and card.type == "operation":
        from . import creations, games  # both build on this module

        op = str(card.value)
        # Every choice checks itself: the picture appears, the word means something, the change adds up.
        # A plain "+" or "×" list would only check by the inverse operation, so it gives way to the colouring.
        first = operation_mission if op == "-" else (
            lambda o, c, r: creations.magic_colouring(creations.season_for(None, month), c, r, op=o))
        build = rng.choice((first, games.secret_code,
                            lambda o, c, r: games.shop(o, c, r, round_prices=shops_printed % 2 == 0)))
        return build(op, child, rng)
    if card is not None and card.type == "nombre" and int(card.value) > 0:
        return counting_mission(int(card.value), child)
    return counting_mission(rng.randint(3, 10), child)
