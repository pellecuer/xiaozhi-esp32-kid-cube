from cubekid_service.catalog import load_catalog
import random
from datetime import datetime

import pytest
from fastapi.testclient import TestClient

from cubekid_service import music
from cubekid_service.app import PENDING_CARD_SECONDS, create_app
from cubekid_service.printing import PrintError


class FakePrinter:
    def __init__(self):
        self.jobs = []
        self.broken = False

    def print_pdf(self, pdf, title):
        if self.broken:
            raise PrintError("printer off")
        self.jobs.append((pdf, title))
        return f"job-{len(self.jobs)}"


class Clock:
    def __init__(self):
        self.now = 1000.0

    def __call__(self):
        return self.now


class Env:
    """The test client and its fakes; unpacks as (client, store, clock)."""

    def __init__(self, tmp_path):
        self.clock = Clock()
        self.printer = FakePrinter()
        self.now = datetime(2026, 12, 18, 17, 30)
        app = create_app(db_path=tmp_path / "t.sqlite3", rng=random.Random(5), clock=self.clock,
                         printer=self.printer, now=lambda: self.now,
                         render=lambda sheet, name: f"{sheet.title}|{name}".encode())
        self.store = app.state.store
        self.store.bind_uid("04a1b2c3d4e5f6", "operation-moins")
        self.store.bind_uid("04A1B2C3D4E5F7", "nombre-4")
        self.client = TestClient(app)

    def __iter__(self):
        return iter((self.client, self.store, self.clock))


@pytest.fixture
def env(tmp_path):
    return Env(tmp_path)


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
    assert reply["sheet"]["kind"] in ("calcul", "code", "boutique")
    assert reply["leds"] == "impression"
    assert reply["say"].startswith("Léa, ")
    if reply["sheet"]["kind"] != "boutique":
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
    assert client.get("/health").json() == {"status": "ok", "service": "cubekid", "cards": len(load_catalog())}


def test_a_mission_is_printed_once(env):
    client, store, _ = env
    store.set_child("Léa", "CE1")
    card(client, "04A1B2C3D4E5F7")
    reply = press(client, "jeu")
    assert reply["print_job_id"] == "job-1"
    assert env.printer.jobs == [(b"Les 4 objets en deux tas|L\xc3\xa9a", "Les 4 objets en deux tas")]


def test_card_alone_prints_nothing(env):
    client, _, _ = env
    assert card(client, "04A1B2C3D4E5F7")["print_job_id"] is None
    assert env.printer.jobs == []


def test_daily_quota_stops_printing_politely(env):
    client, store, _ = env
    store.set_setting("prints_per_day", "2")
    assert press(client, "jeu")["print_job_id"]
    assert press(client, "jeu")["print_job_id"]
    reply = press(client, "jeu")
    assert reply["print_job_id"] is None
    assert reply["sheet"] is None
    assert "Plus de fiche" in reply["say"]
    assert len(env.printer.jobs) == 2
    env.now = datetime(2026, 12, 19, 9, 0)
    assert press(client, "jeu")["print_job_id"]


@pytest.mark.parametrize("hour", [6, 20, 23])
def test_nothing_is_printed_outside_the_parent_hours(env, hour):
    client, _, _ = env
    env.now = datetime(2026, 12, 18, hour, 0)
    reply = press(client, "jeu")
    assert reply["print_job_id"] is None
    assert "heure" in reply["say"]
    assert env.printer.jobs == []


def test_printer_failure_is_said_once_and_not_counted(env):
    client, store, _ = env
    env.printer.broken = True
    reply = press(client, "jeu")
    assert reply["leds"] == "erreur"
    assert "imprimante" in reply["say"]
    assert store.prints_on("2026-12-18") == 0


def test_every_reply_carries_the_parent_volume(env):
    client, store, _ = env
    assert press(client, "jeu")["volume"] == 70
    store.set_setting("max_volume", "85")
    assert press(client, "histoire")["volume"] == 85


def test_evening_story_is_followed_by_a_lullaby(env):
    client, _, _ = env
    assert press(client, "histoire")["music"] is None  # 17:30: a joke, no music
    env.now = datetime(2026, 12, 18, 20, 15)
    reply = press(client, "histoire")
    assert reply["music"] in music.TUNES
    wav = client.get(f"/music/{reply['music']}")
    assert wav.status_code == 200 and wav.content[:4] == b"RIFF"
    assert press(client, "jeu")["music"] is None


@pytest.mark.parametrize("music_id", ["nope", "../t.sqlite3", "parent-000000000000.exe"])
def test_unknown_music_is_refused(env, music_id):
    assert env.client.get(f"/music/{music_id}").status_code == 404
