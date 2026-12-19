"""Playful maths missions: the secret code and the shop.

Both stay inside the level's number range (see missions._draw) and ask for real objects or movement.
"""

from __future__ import annotations

import random

from .missions import Block, Reply, Sheet, _with_name
from .store import Child

# Secret words are small challenges to do once decoded: moving, not sitting.
SECRET_WORDS = {
    "CP": ("DANSE", "SAUTE", "MIME", "TOURNE", "CHANTE"),
    "CE1": ("DANSE", "SAUTE", "TOURNE", "CHANTE", "APPLAUDIS", "GALOPE"),
    "CE2": ("APPLAUDIS", "GALOPE", "JONGLE", "RAMPE", "CHUCHOTE"),
}
SECRET_DARES = {
    "DANSE": "Danse pendant une chanson entière.",
    "SAUTE": "Saute dix fois comme un kangourou.",
    "MIME": "Mime ton animal préféré : un grand doit deviner.",
    "TOURNE": "Tourne trois fois sur toi-même, doucement.",
    "CHANTE": "Chante ta chanson préférée.",
    "APPLAUDIS": "Applaudis le rythme d'une chanson.",
    "GALOPE": "Galope comme un cheval jusqu'à la porte et retour.",
    "JONGLE": "Jongle avec deux chaussettes roulées en boule.",
    "RAMPE": "Rampe sous la table comme un explorateur.",
    "CHUCHOTE": "Chuchote un secret à l'oreille de quelqu'un.",
}
RESULT_RANGE = {"CP": (2, 10), "CE1": (10, 99), "CE2": (100, 999)}
SIGN = {"+": "+", "-": "−", "x": "×"}


def _calc_for(result: int, op: str, level: str, rng: random.Random) -> str:
    if op == "+":
        a = rng.randint(1, result - 1)
        return f"{a} + {result - a}"
    if op == "-":
        a = rng.randint(result + 1, RESULT_RANGE[level][1])
        return f"{a} − {a - result}"
    for b in rng.sample(range(2, 10), 8):
        if result % b == 0 and 2 <= result // b <= 10:
            return f"{result // b} × {b}"
    raise ValueError(f"{result} is not in a times table")


def _pool(op: str, level: str) -> list[int]:
    if op == "x":
        top = {"CP": 2, "CE1": 5, "CE2": 9}[level]
        return sorted({a * b for a in range(2, 11) for b in range(2, top + 1)})
    else:
        low, high = RESULT_RANGE[level]
        if op == "-":
            high -= 1  # leaves room for a bigger first number
        pool = list(range(low, high + 1))
    return pool


def secret_code(op: str, child: Child, rng: random.Random) -> Reply:
    if op == "x" and child.level == "CP":
        op = "+"  # no times tables at CP
    words = SECRET_WORDS[child.level]
    word = rng.choice(words)
    letters = sorted(set(word.replace(" ", "")))
    pool = _pool(op, child.level)
    decoys = rng.sample([c for c in "BKQVWXYZ" if c not in letters], min(3, len(pool) - len(letters)))
    results = rng.sample(pool, len(letters) + len(decoys))
    key = dict(zip(letters + decoys, results))
    calcs = []
    for char in word:
        if char == " ":
            continue
        calcs.append(f"{_calc_for(key[char], op, child.level, rng)} = ____  →  lettre ____")
    grid = tuple(f"{number} = {letter}" for letter, number in sorted(key.items(), key=lambda kv: kv[1]))
    sheet = Sheet(
        kind="code",
        title="Le code secret",
        intro="Chaque résultat donne une lettre. Les lettres, dans l'ordre, forment un défi à faire tout de suite.",
        items=tuple(calcs),
        blocks=(
            Block("key", "La clé du code", grid),
            Block("word", "Le mot secret", tuple("·" if c == " " else "" for c in word)),
            Block("upside_down", "Pour un grand, si besoin", (SECRET_DARES[word],)),
        ),
        footer="Quand tu as le mot secret, fais le défi tout de suite.",
    )
    say = _with_name(child, "Un code secret s'imprime. Résous-le pour découvrir ton défi.")
    return Reply(say=say, emotion="surprised", leds="impression", sheet=sheet)


SHOP_ITEMS = ("une voiture", "une poupée", "un ballon", "un livre", "des crayons", "une peluche",
              "un puzzle", "des billes", "un robot", "une toupie")
PRICES = {"CP": (1, 5), "CE1": (5, 45), "CE2": (50, 450)}
WALLET = {"CP": 10, "CE1": 100, "CE2": 1000}


def shop(op: str, child: Child, rng: random.Random) -> Reply:
    low, high = PRICES[child.level]
    if op == "x":  # keep "times x price" inside the level's range
        low, high = {"CP": (1, 3), "CE1": (2, 10), "CE2": (10, 99)}[child.level]
    names = rng.sample(SHOP_ITEMS, 6)
    prices = {name: rng.randint(low, high) for name in names}
    labels = tuple(f"{price} €" for price in prices.values())
    wallet = WALLET[child.level]
    questions = []
    for i in range(4):
        n1, n2 = names[i], names[(i + 1) % len(names)]
        if op == "+":
            questions.append(f"J'achète {n1} et {n2}. Je paie ____ €")
        elif op == "-":
            questions.append(f"J'ai {wallet} €. J'achète {n1}. Il me reste ____ €")
        else:
            times = rng.randint(2, 3 if child.level == "CP" else 5)
            questions.append(f"J'achète {times} fois {n1}. Je paie ____ €")
    sheet = Sheet(
        kind="boutique",
        title="La boutique",
        intro="Découpe les étiquettes et colle-les sur tes jouets : ta boutique est ouverte. "
              "Joue la marchande ou le marchand avec quelqu'un, puis réponds.",
        items=tuple(questions),
        blocks=(Block("labels", "Les étiquettes", tuple(f"{name} · {label}" for name, label in zip(names, labels))),),
    )
    say = _with_name(child, "Ta boutique s'imprime. Découpe les étiquettes et colle-les sur tes jouets.")
    return Reply(say=say, emotion="happy", leds="impression", sheet=sheet)
