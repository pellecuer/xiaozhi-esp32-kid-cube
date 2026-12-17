import random

import pytest
from fastapi.testclient import TestClient

from cubekid_service.app import PENDING_CARD_SECONDS, create_app


class Clock:
    def __init__(self):
        self.now = 1000.0

    def __call__(self):
        return self.now


@pytest.fixture
def env(tmp_path):
    clock = Clock()
    app = create_app(db_path=tmp_path / "t.sqlite3", rng=random.Random(5), clock=clock)
    store = app.state.store
    store.bind_uid("04a1b2c3d4e5f6", "operation-moins")
    store.bind_uid("04A1B2C3D4E5F7", "nombre-4")
    return TestClient(app), store, clock


def card(client, uid, device="box"):
    return client.post("/events", json={"device_id": device, "event": "card", "uid": uid}).json()


def press(client, button, device="box"):
    return client.post("/events", json={"device_id": device, "event": "button", "button": button}).json()


@pytest.mark.parametrize("level,limit", [("CP", 10), ("CE1", 100), ("CE2", 1000)])
def test_operation_card_then_jeu_prints_the_right_mission_for_each_level(env, level, limit):
    client, store, _ = env
    store.set_child("Léa", level)
    assert "Appuie sur Jeu" in card(client, "04A1B2C3D4E5F6")["say"]
    reply = press(client, "jeu")
    assert reply["sheet"]["kind"] == "calcul"
    assert reply["sheet"]["title"] == "Mission soustractions"
    assert reply["leds"] == "impression"
    assert reply["say"].startswith("Léa, ")
    for item in reply["sheet"]["items"]:
        a, b = (int(x) for x in item.split(" = ")[0].split(" − "))
        assert 0 < a - b and a <= limit


def test_card_is_used_once(env):
    client, store, _ = env
    card(client, "04A1B2C3D4E5F7")
    assert "4 objets" in press(client, "jeu")["say"]
    assert press(client, "jeu")["sheet"]["kind"] == "compter"  # a new random count, not the card again


def test_old_card_is_forgotten(env):
    client, _, clock = env
    card(client, "04A1B2C3D4E5F6")
    clock.now += PENDING_CARD_SECONDS + 1
    assert press(client, "jeu")["sheet"]["kind"] == "compter"


def test_cards_are_per_box(env):
    client, _, _ = env
    card(client, "04A1B2C3D4E5F6", device="box-1")
    assert press(client, "jeu", device="box-2")["sheet"]["kind"] == "compter"


def test_unknown_card_asks_for_a_grown_up(env):
    client, _, _ = env
    reply = card(client, "0499999999")
    assert reply["emotion"] == "confused"
    assert reply["sheet"] is None


@pytest.mark.parametrize("payload", [
    {"device_id": "box", "event": "card"},
    {"device_id": "box", "event": "card", "uid": "not-hex!"},
    {"device_id": "box", "event": "button"},
    {"device_id": "box", "event": "button", "button": "parle"},
    {"device_id": "", "event": "button", "button": "jeu"},
])
def test_bad_events_are_rejected(env, payload):
    client, _, _ = env
    assert client.post("/events", json=payload).status_code == 422


def test_erase_all_resets_the_profile(env):
    client, store, _ = env
    store.set_child("Léa", "CE2")
    store.erase_all()
    assert store.get_child().name == ""
    assert store.card_for_uid("04A1B2C3D4E5F6") is None


def test_health(env):
    client, _, _ = env
    assert client.get("/health").json() == {"status": "ok", "cards": 30}
