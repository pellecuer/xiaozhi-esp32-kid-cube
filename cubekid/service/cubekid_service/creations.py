"""The Créer button: a "coloriage magique", a colouring page where each square holds a sum.

The result of the sum gives the colour; squares whose result is not in the key stay white.
The picture follows the season (or the season card placed before), the sums follow the
child's level. The drawing is black line art only: the child brings the colours.
The picture is the control of error: a square in the wrong colour shows at once.
The Jeu button with an operation card prints the same page with only that operation (`op`).
"""

from __future__ import annotations

import random

from .catalog import Card
from .missions import Block, Reply, Sheet, _with_name
from .store import Child

# Colour name -> swatch shown in the key only (the picture itself stays line art).
COLOURS = {
    "Y": ("jaune", "#f2c200"),
    "O": ("orange", "#f08a24"),
    "R": ("rouge", "#d63a2f"),
    "G": ("vert", "#3c9a4a"),
    "M": ("marron", "#8a5a2b"),
    "B": ("bleu", "#2f6fd0"),
}

# 9 x 9 pictures. "." stays white.
PICTURES = {
    "hiver": ("Le sapin d'hiver", (
        "....Y....",
        "...GGG...",
        "..GGGGG..",
        "...GGG...",
        "..GGRGG..",
        ".GGGGGGG.",
        "GGRGGGRGG",
        "....M....",
        "...MMM...",
    )),
    "printemps": ("Les tulipes du printemps", (
        ".R..R..R.",
        ".RR.R.RR.",
        ".RRRRRRR.",
        ".RRRRRRR.",
        "..RRRRR..",
        "....G....",
        ".GG.G.GG.",
        "..GGGGG..",
        "....G....",
    )),
    "ete": ("Le soleil d'été", (
        "Y...Y...Y",
        ".Y.....Y.",
        "...OOO...",
        "..OOOOO..",
        "YYOOOOOYY",
        "..OOOOO..",
        "...OOO...",
        ".Y.....Y.",
        "Y...Y...Y",
    )),
    "automne": ("Le champignon d'automne", (
        "...RRR...",
        ".RRRRRRR.",
        "RR.RRR.RR",
        "RRRRRRRRR",
        "RRRR.RRRR",
        "...MMM...",
        "...MMM...",
        "..GMMMG..",
        "GGGGGGGGG",
    )),
}

SEASON_OF_MONTH = {12: "hiver", 1: "hiver", 2: "hiver", 3: "printemps", 4: "printemps", 5: "printemps",
                   6: "ete", 7: "ete", 8: "ete", 9: "automne", 10: "automne", 11: "automne"}

# Possible results per level: small sums in CP, up to 20 in CE1, times tables in CE2.
_PRODUCTS = sorted({a * b for a in range(2, 10) for b in range(2, 10)})
RESULTS = {"CP": list(range(2, 11)), "CE1": list(range(11, 21)), "CE2": [p for p in _PRODUCTS if p <= 60]}
# Results that give the colours: ones with many ways to get there, so the squares of one colour
# do not all show the same sum (5 + 2, 4 + 3, 6 + 1… rather than 1 + 1 everywhere).
KEY_RESULTS = {"CP": list(range(5, 11)), "CE1": list(range(12, 20)), "CE2": [12, 16, 18, 24, 36]}

# With an operation card: (all results, colour results) per operation and level.
# CE1 knows the tables of 2 to 5, CE2 all of them; CP has no times tables, so "×" becomes "+".
_CE1_PRODUCTS = sorted({a * b for a in range(2, 11) for b in range(2, 6)})
OP_RESULTS = {
    ("+", "CP"): (RESULTS["CP"], KEY_RESULTS["CP"]),
    ("+", "CE1"): (list(range(11, 21)), list(range(12, 20))),
    ("+", "CE2"): (list(range(22, 100)), [42, 55, 63, 71, 86]),
    ("x", "CE1"): (_CE1_PRODUCTS, [10, 12, 20, 24, 30]),
    ("x", "CE2"): (RESULTS["CE2"], KEY_RESULTS["CE2"]),
}


def _calc_for(result: int, op: str, level: str, rng: random.Random) -> str:
    """A calculation with only `op` whose result is `result`."""
    if op == "+":
        low = 11 if level == "CE2" else 1
        a = rng.randint(low, result - low)
        return f"{a}+{result - a}"
    top = 5 if level == "CE1" else 9
    pairs = [(a, result // a) for a in range(2, 11) if result % a == 0 and 2 <= result // a <= top]
    a, b = rng.choice(pairs)
    return f"{a}×{b}"


def _sum_for(result: int, level: str, rng: random.Random) -> str:
    """A sum whose result is `result`, written the way the level knows."""
    if level == "CP":
        a = rng.randint(1, result - 1)
        return f"{a}+{result - a}"
    if level == "CE1":
        if rng.random() < 0.5:
            a = rng.randint(result - 10, 10)
            return f"{a}+{result - a}"
        b = rng.randint(2, 9)
        return f"{result + b}−{b}"
    pairs = [(a, result // a) for a in range(2, 10) if result % a == 0 and 2 <= result // a <= 9]
    a, b = rng.choice(pairs)
    return f"{a}×{b}"


def season_for(card: Card | None, month: int) -> str:
    if card is not None and card.type == "saison" and str(card.value) in PICTURES:
        return str(card.value)
    return SEASON_OF_MONTH.get(month, "hiver")


def magic_colouring(season: str, child: Child, rng: random.Random, op: str | None = None) -> Reply:
    title, rows = PICTURES[season]
    level = child.level if child.level in RESULTS else "CE1"
    if op == "x" and level == "CP":
        op = "+"  # no times tables at CP
    if op is None:
        all_results, key_results = RESULTS[level], KEY_RESULTS[level]
        calc = lambda result: _sum_for(result, level, rng)  # noqa: E731
    else:
        all_results, key_results = OP_RESULTS[(op, level)]
        calc = lambda result: _calc_for(result, op, level, rng)  # noqa: E731
    letters = sorted({ch for row in rows for ch in row if ch != "."})
    results = rng.sample(key_results, len(letters))
    target = dict(zip(letters, results))
    blank = [r for r in all_results if r not in results]
    grid = []
    for row in rows:
        cells = []
        for ch in row:
            result = target[ch] if ch != "." else rng.choice(blank)
            cells.append(calc(result))
        grid.append("\t".join(cells))
    key = tuple(f"{target[ch]}\t{COLOURS[ch][0]}\t{COLOURS[ch][1]}" for ch in letters)
    with_doudou = f" Montre-le à {child.doudou} quand tu as fini." if child.doudou else ""
    sheet = Sheet(
        kind="coloriage",
        title="Coloriage magique",
        intro=(f"{title}. Calcule chaque case, puis colorie-la de la couleur de son résultat. "
               f"Si le résultat n'est pas dans la liste, la case reste blanche.{with_doudou}"),
        items=(),
        blocks=(Block("palette", "Les couleurs", key), Block("mosaic", "", tuple(grid))),
        footer="Prends ton temps : un dessin se cache dans les calculs. "
               "Si une case ne va pas avec le dessin, refais son calcul.",
    )
    say = _with_name(child, "Ton coloriage magique t'attend à l'imprimante. Chaque calcul te donne une couleur.")
    return Reply(say=say, emotion="happy", leds="impression", sheet=sheet)


def creer(card: Card | None, child: Child, rng: random.Random, month: int) -> Reply:
    return magic_colouring(season_for(card, month), child, rng)
