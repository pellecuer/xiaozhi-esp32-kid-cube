"""Playful maths missions: the secret code and the shop.

Both stay inside the level's number range (see missions._draw) and ask for real objects or movement.
Both check themselves: the decoded word is one of the dares listed on the sheet, and each purchase
says which inverse operation gives the starting number back.
"""

from __future__ import annotations

import random

from .missions import SIGNS, Block, Reply, Sheet, _with_name, rounds_for
from .store import Child

# Secret words are small challenges to do once decoded: moving, not sitting. The sheet lists the
# level's words, so the child knows alone whether the decoded word is right.
SECRET_WORDS = {
    "CP": ("DANSE", "SAUTE", "MIME", "TOURNE", "CHANTE"),
    "CE1": ("DANSE", "SAUTE", "TOURNE", "CHANTE", "APPLAUDIS", "GALOPE"),
    "CE2": ("APPLAUDIS", "GALOPE", "JONGLE", "RAMPE", "CHUCHOTE"),
}
RESULT_RANGE = {"CP": (2, 10), "CE1": (10, 99), "CE2": (100, 999)}


def _calc_for(result: int, op: str, level: str, rng: random.Random) -> tuple[int, int]:
    """Two numbers a, b with a op b == result."""
    if op == "+":
        a = rng.randint(1, result - 1)
        return a, result - a
    if op == "-":
        a = rng.randint(result + 1, RESULT_RANGE[level][1])
        return a, a - result
    for b in rng.sample(range(2, 10), 8):
        if result % b == 0 and 2 <= result // b <= 10:
            return result // b, b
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
    calcs, rounds = [], []
    for char in word:
        if char == " ":
            continue
        a, b = _calc_for(key[char], op, child.level, rng)
        calcs.append(f"{a} {SIGNS[op]} {b} = ____  →  lettre ____")
        rounds.append(rounds_for(a, op, b))

    grid = tuple(f"{number} = {letter}" for letter, number in sorted(key.items(), key=lambda kv: kv[1]))
    sheet = Sheet(
        kind="code",
        title="Le code secret",
        intro="Chaque résultat donne une lettre. Les lettres, dans l'ordre, forment un défi à faire tout de suite. "
              "Si un résultat n'est pas dans la clé, ou si le mot n'est pas dans la liste des défis, "
              "refais le calcul qui coince.",
        items=tuple(calcs),
        rounds=tuple(rounds) if child.level == "CP" else (),
        blocks=(
            Block("key", "La clé du code", grid),
            Block("word", "Le mot secret", tuple("·" if c == " " else "" for c in word)),
            Block("key", "Ton mot est l'un de ceux-là", tuple(words)),
        ),
        footer="Quand tu as le mot secret, fais le défi tout de suite.",
    )
    say = _with_name(child, "Un code secret s'imprime. Résous-le pour découvrir ton défi.")
    return Reply(say=say, emotion="surprised", leds="impression", sheet=sheet)


SHOP_ITEMS = ("une voiture", "une poupée", "un ballon", "un livre", "des crayons", "une peluche",
              "un puzzle", "des billes", "un robot", "une toupie")
PRICES = {"CP": (1, 5), "CE1": (5, 45), "CE2": (50, 450)}
# Round prices first (no carry: 100 − 30), then prices with a carry on the next shop sheet (100 − 37).
ROUND_PRICES = {"CP": range(1, 6), "CE1": range(10, 50, 10), "CE2": range(100, 500, 100)}
WALLET = {"CP": 10, "CE1": 100, "CE2": 1000}


def _price(level: str, round_prices: bool, rng: random.Random) -> int:
    if round_prices or level == "CP":
        return rng.choice(ROUND_PRICES[level])
    low, high = PRICES[level]
    while True:  # not a round price: a carry is needed somewhere
        price = rng.randint(low, high)
        if price % 10:
            return price


def shop(op: str, child: Child, rng: random.Random, round_prices: bool = True) -> Reply:
    level = child.level
    names = rng.sample(SHOP_ITEMS, 6)
    if op == "x":  # keep "times x price" inside the level's range
        low, high = {"CP": (1, 3), "CE1": (2, 10), "CE2": (10, 99)}[level]
        prices = {name: rng.randint(low, high) for name in names}
    else:
        prices = {name: _price(level, round_prices, rng) for name in names}
    labels = tuple(f"{price} €" for price in prices.values())
    wallet = WALLET[level]
    questions, checks, rounds = [], [], []
    for i in range(4):
        n1, n2 = names[i], names[(i + 1) % len(names)]
        p1, p2 = prices[n1], prices[n2]
        if op == "+":
            questions.append(f"J'achète {n1} et {n2}. Je paie ____ €")
            checks.append(f"Vérifie : ce que tu paies − {p2} € doit redonner {p1} €.")
            rounds.append(rounds_for(p1, "+", p2))
        elif op == "-":
            questions.append(f"J'ai {wallet} €. J'achète {n1}. Il me reste ____ €")
            checks.append(f"Vérifie : {p1} € + ce qui te reste doit faire {wallet} €.")
            rounds.append(rounds_for(wallet, "-", p1))
        else:
            times = rng.randint(2, 3 if level == "CP" else 5)
            questions.append(f"J'achète {times} fois {n1}. Je paie ____ €")
            checks.append(f"Vérifie : {' + '.join([str(p1)] * times)} doit donner le même nombre.")
            rounds.append(rounds_for(times, "x", p1))
    cp = level == "CP"
    sheet = Sheet(
        kind="boutique",
        title="La boutique",
        intro="Découpe les étiquettes et colle-les sur tes jouets : ta boutique est ouverte. "
              "Joue la marchande ou le marchand avec quelqu'un, puis réponds. "
              + ("Les ronds servent à vérifier : colorie-les, barre ceux que tu dépenses, compte."
                 if cp else "Sous chaque achat, une ligne te dit comment vérifier sans aide."),
        items=tuple(questions),
        checks=() if cp else tuple(checks),
        rounds=tuple(rounds) if cp else (),
        blocks=(Block("labels", "Les étiquettes", tuple(f"{name} · {label}" for name, label in zip(names, labels))),),
    )
    say = _with_name(child, "Ta boutique s'imprime. Découpe les étiquettes et colle-les sur tes jouets.")
    return Reply(say=say, emotion="happy", leds="impression", sheet=sheet)
