import random
import re

import pytest

from cubekid_service import missions
from cubekid_service.catalog import load_catalog
from cubekid_service.store import LEVELS, Child

CATALOG = load_catalog()
BANNED = re.compile(r"\b(score|note|points?|record|chrono|vite|bravo|parfait|gagn\w*|perdu|classement|meilleur)\b",
                    re.IGNORECASE)


def sentences(text):
    return [s for s in re.split(r"(?<=[.!?])\s+", text.strip()) if s]


def all_replies():
    rng = random.Random(1)
    for level in LEVELS:
        for name in ("", "Léa"):
            child = Child(name=name, level=level)
            for button in ("histoire", "jeu", "creer"):
                yield missions.on_button(button, None, child, rng)
            for card in CATALOG.values():
                yield missions.on_button("jeu", card, child, rng)
    for card in [*CATALOG.values(), None]:
        yield missions.on_card(card)


def test_catalog_has_the_30_v1_cards():
    assert len(CATALOG) == 30
    types = [c.type for c in CATALOG.values()]
    assert types.count("nombre") == 10
    assert {c.value for c in CATALOG.values() if c.type == "operation"} == {"+", "-", "x"}
    assert types.count("saison") == 4


@pytest.mark.parametrize("reply", list(all_replies()))
def test_every_reply_follows_the_product_rules(reply):
    # Stories, jokes and rhymes (long) are told whole; everything else is at most 3 sentences.
    assert 1 <= len(sentences(reply.say)) <= (12 if reply.long else 3)
    assert not reply.say.rstrip().endswith("?")
    assert reply.emotion in missions.EMOTIONS
    assert reply.leds in missions.LED_PATTERNS
    texts = [reply.say]
    if reply.sheet:
        texts += [reply.sheet.title, reply.sheet.intro, reply.sheet.footer, *reply.sheet.items]
    for text in texts:
        assert not BANNED.search(text), text


@pytest.mark.parametrize("level,limit", [("CP", 10), ("CE1", 100), ("CE2", 1000)])
@pytest.mark.parametrize("op", ["+", "-"])
def test_additions_and_subtractions_stay_in_the_level_range(level, limit, op):
    rng = random.Random(42)
    for _ in range(50):
        problems = missions.make_problems(op, level, rng)
        assert len(problems) == missions._PROBLEM_COUNT[level]
        assert len({(p.a, p.b) for p in problems}) == len(problems)
        for p in problems:
            result = p.a + p.b if op == "+" else p.a - p.b
            assert 0 < result <= limit
            assert p.a <= limit and p.b <= limit


def test_times_tables_follow_the_curriculum():
    rng = random.Random(7)
    cp = missions.make_problems("x", "CP", rng)
    assert all(p.a * p.b <= 10 and "tas" in p.text for p in cp)
    ce1 = missions.make_problems("x", "CE1", rng)
    assert all(2 <= p.b <= 5 and p.a <= 10 for p in ce1)
    ce2 = missions.make_problems("x", "CE2", rng)
    assert all(2 <= p.b <= 9 and p.a <= 10 for p in ce2)


@pytest.mark.parametrize("level", LEVELS)
def test_number_card_gives_a_counting_sheet_for_each_level(level):
    card = CATALOG["nombre-7"]
    reply = missions.on_button("jeu", card, Child("", level), random.Random(0))
    assert reply.sheet.kind == "compter"
    assert "7 objets" in reply.say
    if level == "CP":
        assert len(reply.sheet.items) == 7


def test_same_seed_gives_the_same_mission():
    child = Child("", "CE1")
    card = CATALOG["operation-plus"]
    a = missions.on_button("jeu", card, child, random.Random(3))
    b = missions.on_button("jeu", card, child, random.Random(3))
    assert a == b
