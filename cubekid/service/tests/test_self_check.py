"""Every sheet carries its own control of error: the child knows alone whether it is right."""

import random
import re

import pytest

from cubekid_service import games, missions
from cubekid_service.catalog import load_catalog
from cubekid_service.store import LEVELS, Child

CATALOG = load_catalog()
OPS = ("+", "-", "x")


def _rounds_total(rounds: str) -> int:
    return sum(int(g) for g in rounds.split("|"))


@pytest.mark.parametrize("level", LEVELS)
@pytest.mark.parametrize("op", OPS)
def test_calculation_sheet_says_how_to_check_each_line(level, op):
    sheet = missions.operation_mission(op, Child("Emma", level), random.Random(4)).sheet
    problems = missions.make_problems(op, level, random.Random(4))
    if level == "CP":
        assert sheet.checks == () and len(sheet.rounds) == len(sheet.items)
        for p, rounds in zip(problems, sheet.rounds):
            assert _rounds_total(rounds) == (p.a + p.b if op == "+" else p.a if op == "-" else p.a * p.b)
    else:
        assert sheet.rounds == () and len(sheet.checks) == len(sheet.items)
        assert all(c.startswith("Vérifie : ") for c in sheet.checks)
        if op == "-":
            for p, check in zip(problems, sheet.checks):
                assert check == f"Vérifie : ton résultat + {p.b} doit redonner {p.a}."


@pytest.mark.parametrize("a,b", [(3, 4), (7, 7), (2, 9)])
def test_times_check_is_a_different_calculation_with_the_same_result(a, b):
    left = missions.check_for(a, "x", b).split(" doit")[0].removeprefix("Vérifie : ")
    assert left != f"{a} × {b}"
    assert eval(left.replace("×", "*")) == a * b


@pytest.mark.parametrize("level", LEVELS)
@pytest.mark.parametrize("op", OPS)
def test_secret_word_is_among_the_listed_words(level, op):
    for seed in range(10):
        sheet = games.secret_code(op, Child("Emma", level), random.Random(seed)).sheet
        words = next(b for b in sheet.blocks if b.title.startswith("Ton mot"))
        assert set(words.entries) == set(games.SECRET_WORDS[level])
        assert not any(b.kind == "upside_down" for b in sheet.blocks)  # no answer printed upside down
        assert bool(sheet.rounds) == (level == "CP")


@pytest.mark.parametrize("level", LEVELS)
def test_shop_change_checks_by_addition(level):
    sheet = games.shop("-", Child("Emma", level), random.Random(5)).sheet
    wallet = games.WALLET[level]
    if level == "CP":
        assert all(_rounds_total(r) == wallet for r in sheet.rounds)
    else:
        assert all(re.fullmatch(rf"Vérifie : \d+ € \+ ce qui te reste doit faire {wallet} €\.", c)
                   for c in sheet.checks)


@pytest.mark.parametrize("level,step", [("CE1", 10), ("CE2", 100)])
def test_shop_starts_with_round_prices_then_carries(level, step):
    for seed in range(10):
        round_sheet = games.shop("-", Child("Emma", level), random.Random(seed), round_prices=True).sheet
        carry_sheet = games.shop("-", Child("Emma", level), random.Random(seed), round_prices=False).sheet
        prices = lambda sheet: [int(e.split(" · ")[1].split()[0]) for e in sheet.blocks[0].entries]  # noqa: E731
        assert all(p % step == 0 for p in prices(round_sheet))
        assert all(p % 10 for p in prices(carry_sheet))


def test_shop_alternates_round_and_carry_sheets():
    card, child = CATALOG["operation-moins"], Child("Emma", "CE1")
    for printed, round_ in ((0, True), (1, False), (2, True)):
        for seed in range(30):
            reply = missions.on_button("jeu", card, child, random.Random(seed), shops_printed=printed)
            if reply.sheet.kind == "boutique":
                prices = [int(e.split(" · ")[1].split()[0]) for e in reply.sheet.blocks[0].entries]
                assert all((p % 10 == 0) == round_ for p in prices)


@pytest.mark.parametrize("op,kinds", [("+", {"coloriage", "code", "boutique"}), ("x", {"coloriage", "code", "boutique"}),
                                      ("-", {"calcul", "code", "boutique"})])
def test_operation_card_never_prints_a_list_without_control(op, kinds):
    card = next(c for c in CATALOG.values() if c.type == "operation" and c.value == op)
    seen = {missions.on_button("jeu", card, Child("Emma", level), random.Random(seed)).sheet.kind
            for level in LEVELS for seed in range(20)}
    assert seen == kinds


def test_footer_leaves_showing_the_sheet_optional():
    assert missions.SHEET_FOOTER == "Si tu veux, montre-la à quelqu'un."
