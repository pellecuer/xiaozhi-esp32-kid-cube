import random
import re
import sqlite3

import pytest

from cubekid_service import missions
from cubekid_service.catalog import load_catalog
from cubekid_service.store import Child, Store
from cubekid_service.stories import EVENING_FROM, load_library, load_rhymes, tell

from .test_missions import BANNED

CATALOG = load_catalog()
ANIMALS = [c for c in CATALOG.values() if c.type == "animal"]
STORIES, JOKES = load_library()

CHILD = Child("Zoé", "CE2", "Pompon")


def histoire(card=None, hour=20, validated=None, seed=0):
    return missions.on_button("histoire", card, CHILD, random.Random(seed), hour=hour,
                              validated=validated or set(), animals=ANIMALS)


def test_daytime_gives_a_joke():
    reply = histoire(hour=EVENING_FROM - 1)
    assert reply.say in JOKES + load_rhymes()
    assert reply.sheet is None


def test_evening_gives_a_personalised_story():
    texts = {histoire(seed=s).say for s in range(30)}
    assert all("Zoé" in t for t in texts)
    assert all("{" not in t for t in texts)
    assert any("Pompon" in t for t in texts)


def test_sensitive_story_waits_for_the_parent():
    sensitive = [s for s in STORIES if s.sensitive]
    assert sensitive
    told = {histoire(seed=s).say for s in range(60)}
    assert not any(tell(s, CHILD, None) in told for s in sensitive)
    told = {histoire(seed=s, validated={sensitive[0].id}).say for s in range(60)}
    assert tell(sensitive[0], CHILD, None) in told


@pytest.mark.parametrize("animal", ANIMALS, ids=lambda c: c.id)
def test_animal_card_puts_the_animal_in_the_story_with_the_right_article(animal):
    text = histoire(card=animal).say
    assert animal.label in text
    assert not re.search(r"\b(un|le) (girafe|tortue|abeille)\b", text)
    assert "le éléphant" not in text and "le ours" not in text


def test_no_doudou_and_no_name_still_read_well():
    story = next(s for s in STORIES if s.id == "phare")
    text = tell(story, Child("", "CP"), None)
    assert "Sam" in text and "son doudou" in text
    assert "Son doudou décida" in text  # capitalised at the start of a sentence


def test_stories_and_jokes_follow_the_tone_rules():
    for text in [*JOKES, *(tell(s, CHILD, ANIMALS[0]) for s in STORIES)]:
        assert not BANNED.search(text), text
        assert not text.rstrip().endswith("?")


def test_old_database_gets_the_doudou_column(tmp_path):
    path = tmp_path / "old.sqlite3"
    db = sqlite3.connect(path)
    db.execute("CREATE TABLE child (id INTEGER PRIMARY KEY CHECK (id = 1), name TEXT NOT NULL DEFAULT '', "
               "level TEXT NOT NULL DEFAULT 'CP')")
    db.execute("INSERT INTO child (id, name, level) VALUES (1, 'Zoé', 'CE1')")
    db.commit()
    db.close()
    store = Store(path)
    assert store.get_child() == Child("Zoé", "CE1", "")
    store.set_child("Zoé", "CE1", "Pompon")
    assert store.get_child().doudou == "Pompon"


def test_two_presses_in_a_row_tell_two_different_stories():
    import random

    from cubekid_service import stories
    from cubekid_service.store import Child

    child = Child(name="Emma", level="CE2", doudou="Boulgom")
    rng = random.Random(1)
    told = [stories.histoire(None, child, rng, 20, set(), ANIMALS).say for _ in range(10)]
    assert all(a != b for a, b in zip(told, told[1:]))
    jokes = [stories.histoire(None, child, rng, 10, set(), ANIMALS).say for _ in range(10)]
    assert all(a != b for a, b in zip(jokes, jokes[1:]))


def test_de_before_a_vowel_is_elided():
    from cubekid_service import stories
    from cubekid_service.store import Child

    jardin = next(s for s in stories.load_library()[0] if s.id == "jardin")
    assert "jardin d'Emma" in stories.tell(jardin, Child(name="Emma", level="CE2"), None)
    assert "jardin de Zoé" in stories.tell(jardin, Child(name="Zoé", level="CE2"), None)


def test_rhymes_are_said_in_the_daytime_too():
    said = {histoire(hour=10, seed=s).say for s in range(40)}
    assert said & set(load_rhymes()) and said & set(JOKES)
