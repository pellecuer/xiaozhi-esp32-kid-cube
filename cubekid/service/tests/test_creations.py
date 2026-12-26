import random
import re

import pytest

from cubekid_service import creations, missions
from cubekid_service.catalog import load_catalog
from cubekid_service.render import sheet_html
from cubekid_service.store import Child


def _value(cell: str) -> int:
    a, op, b = re.fullmatch(r"(\d+)([+−×])(\d+)", cell).groups()
    return {"+": int(a) + int(b), "−": int(a) - int(b), "×": int(a) * int(b)}[op]


@pytest.mark.parametrize("level", ["CP", "CE1", "CE2"])
@pytest.mark.parametrize("season", list(creations.PICTURES))
def test_every_square_gives_the_colour_of_the_picture(level, season):
    for seed in range(5):
        reply = creations.magic_colouring(season, Child("Emma", level, "Boulgom"), random.Random(seed))
        palette, mosaic = reply.sheet.blocks
        colour_of = {int(e.split("\t")[0]): e.split("\t")[1] for e in palette.entries}
        _, rows = creations.PICTURES[season]
        for row, line in zip(rows, mosaic.entries):
            for ch, cell in zip(row, line.split("\t")):
                value = _value(cell)
                assert value in creations.RESULTS[level]
                if ch == ".":
                    assert value not in colour_of
                else:
                    assert colour_of[value] == creations.COLOURS[ch][0]


def test_sums_stay_in_reach_of_the_level():
    rng = random.Random(3)
    for _ in range(300):
        assert re.fullmatch(r"\d\+\d+", creations._sum_for(rng.randint(2, 10), "CP", rng))
        cell = creations._sum_for(rng.randint(11, 20), "CE1", rng)
        assert "×" not in cell and all(int(n) <= 29 for n in re.findall(r"\d+", cell))
        a, b = map(int, creations._sum_for(rng.choice(creations.RESULTS["CE2"]), "CE2", rng).split("×"))
        assert 2 <= a <= 9 and 2 <= b <= 9


def test_season_comes_from_the_card_then_the_month():
    catalog = load_catalog()
    assert creations.season_for(catalog["saison-ete"], 12) == "ete"
    assert creations.season_for(None, 12) == "hiver"
    assert creations.season_for(catalog["nombre-3"], 4) == "printemps"


def test_creer_button_prints_a_colouring_page_and_says_little():
    reply = missions.on_button("creer", None, Child("Emma", "CE2", "Boulgom"), random.Random(0), month=10)
    assert reply.sheet.kind == "coloriage" and "champignon" in reply.sheet.intro
    assert "Boulgom" in reply.sheet.intro
    assert reply.say.count(".") <= 3
    html = sheet_html(reply.sheet, "Emma")
    assert html.count("<td>") == 81 and html.count('class="palette"') == 1


@pytest.mark.parametrize("level", ["CP", "CE1", "CE2"])
@pytest.mark.parametrize("op", ["+", "x"])
def test_operation_card_colouring_uses_only_that_operation(level, op):
    sign = "+" if op == "+" or level == "CP" else "×"  # no times tables at CP
    for season in creations.PICTURES:
        for seed in range(5):
            reply = creations.magic_colouring(season, Child("Emma", level), random.Random(seed), op=op)
            palette, mosaic = reply.sheet.blocks
            colour_of = {int(e.split("\t")[0]): e.split("\t")[1] for e in palette.entries}
            _, rows = creations.PICTURES[season]
            for row, line in zip(rows, mosaic.entries):
                for ch, cell in zip(row, line.split("\t")):
                    assert sign in cell and len(cell) <= 5, cell
                    value = _value(cell)
                    if ch == ".":
                        assert value not in colour_of
                    else:
                        assert colour_of[value] == creations.COLOURS[ch][0]
                    if sign == "×":
                        a, b = map(int, cell.split("×"))
                        assert b <= (5 if level == "CE1" else 9)
