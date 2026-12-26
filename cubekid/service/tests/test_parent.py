import random
import re
from datetime import datetime

import pytest
from fastapi.testclient import TestClient

from cubekid_service.app import create_app
from cubekid_service.parent import LOCK_SECONDS, MAX_FAILURES, SESSION_SECONDS


class Clock:
    now = 1000.0

    def __call__(self):
        return self.now


class NoPrinter:
    def print_pdf(self, pdf, title):
        return "job"


@pytest.fixture
def ctx(tmp_path):
    clock = Clock()
    app = create_app(db_path=tmp_path / "p.sqlite3", rng=random.Random(1), clock=clock, printer=NoPrinter(),
                     now=lambda: datetime(2026, 12, 18, 10, 0), render=lambda s, n: b"%PDF")
    return TestClient(app), app.state.store, clock


def setup_pin(client, pin="2468"):
    return client.post("/parent/setup", data={"pin": pin, "pin2": pin})


def test_first_visit_asks_for_a_pin_then_opens_the_dashboard(ctx):
    client, store, _ = ctx
    assert "choisis un code parent" in client.get("/parent").text
    assert setup_pin(client).status_code == 200
    assert "Profil" in client.get("/parent").text
    assert store.get_setting("parent_pin") != "2468"  # stored hashed


@pytest.mark.parametrize("pin,pin2", [("12", "12"), ("abcd", "abcd"), ("1234", "1235")])
def test_bad_pins_are_refused(ctx, pin, pin2):
    client, store, _ = ctx
    assert client.post("/parent/setup", data={"pin": pin, "pin2": pin2}).status_code == 400
    assert store.get_setting("parent_pin") == ""


def test_settings_need_a_session(ctx):
    client, store, _ = ctx
    setup_pin(client)
    client.cookies.clear()
    client.post("/parent/profile", data={"name": "Intrus", "level": "CE2"})
    assert store.get_child().name == ""
    assert "Entre le code parent" in client.get("/parent").text


def test_login_and_throttling(ctx):
    client, _, clock = ctx
    setup_pin(client)
    client.cookies.clear()
    for _ in range(MAX_FAILURES):
        assert client.post("/parent/login", data={"pin": "0000"}).status_code == 401
    assert client.post("/parent/login", data={"pin": "2468"}).status_code == 429
    clock.now += LOCK_SECONDS + 1
    assert client.post("/parent/login", data={"pin": "2468"}).status_code == 200
    assert "Profil" in client.get("/parent").text


def test_session_expires(ctx):
    client, _, clock = ctx
    setup_pin(client)
    clock.now += SESSION_SECONDS + 1
    assert "Entre le code parent" in client.get("/parent").text


def test_profile_prints_and_volume_are_saved(ctx):
    client, store, _ = ctx
    setup_pin(client)
    client.post("/parent/profile", data={"name": "Zoé", "level": "CE2"})
    client.post("/parent/prints", data={"per_day": 2, "start": "09:00", "end": "19:30"})
    client.post("/parent/volume", data={"max_volume": 55})
    assert store.get_child().name == "Zoé" and store.get_child().level == "CE2"
    assert (store.get_setting("prints_per_day"), store.get_setting("print_from"),
            store.get_setting("print_until"), store.get_setting("max_volume")) == ("2", "09:00", "19:30", "55")


@pytest.mark.parametrize("path,data", [
    ("/parent/profile", {"name": "<script>", "level": "CE2"}),
    ("/parent/profile", {"name": "Zoé", "level": "6e"}),
    ("/parent/prints", {"per_day": 50, "start": "09:00", "end": "19:00"}),
    ("/parent/prints", {"per_day": 2, "start": "19:00", "end": "09:00"}),
    ("/parent/volume", {"max_volume": 150}),
    ("/parent/cards", {"uid": "zz", "card_id": "nombre-1"}),
    ("/parent/cards", {"uid": "04A1B2C3", "card_id": "dragon"}),
])
def test_invalid_input_is_refused(ctx, path, data):
    client, _, _ = ctx
    setup_pin(client)
    assert client.post(path, data=data).status_code == 400


def test_a_card_read_by_the_box_can_be_registered(ctx):
    client, store, _ = ctx
    setup_pin(client)
    client.post("/events", json={"device_id": "box", "event": "card", "uid": "04aabbccddeeff"})
    page = client.get("/parent").text
    assert "04AABBCCDDEEFF" in page
    client.post("/parent/cards", data={"uid": "04AABBCCDDEEFF", "card_id": "operation-plus"})
    assert store.card_for_uid("04AABBCCDDEEFF") == "operation-plus"
    assert "carte inconnue" not in client.get("/parent").text
    client.post("/parent/cards/remove", data={"uid": "04AABBCCDDEEFF"})
    assert store.bindings() == {}


def test_erase_all_needs_the_word_and_wipes_everything(ctx):
    client, store, _ = ctx
    setup_pin(client)
    client.post("/parent/profile", data={"name": "Zoé", "level": "CE1"})
    assert client.post("/parent/erase", data={"confirm": "oui"}).status_code == 400
    assert store.get_child().name == "Zoé"
    client.post("/parent/erase", data={"confirm": "effacer"})
    assert store.get_child().name == ""
    assert store.get_setting("parent_pin") == ""
    assert "choisis un code parent" in client.get("/parent").text


def test_names_are_escaped_in_the_page(ctx):
    client, store, _ = ctx
    setup_pin(client)
    store.set_child("O'Neil", "CP")
    assert "O&#39;Neil" in client.get("/parent").text


def test_api_docs_are_not_exposed(ctx):
    client, _, _ = ctx
    assert client.get("/docs").status_code == 404


def test_parent_validates_a_sensitive_story(ctx):
    client, store, _ = ctx
    setup_pin(client)
    client.post("/parent/profile", data={"name": "Zoé", "level": "CE2", "doudou": "Pompon"})
    page = client.get("/parent").text
    assert "Le noir qui avait peur" in page and "en attente" in page
    client.post("/parent/stories", data={"story_id": "noir", "action": "valider"})
    assert store.validated_stories() == {"noir"}
    client.post("/parent/stories", data={"story_id": "noir", "action": "retirer"})
    assert store.validated_stories() == set()
    assert client.post("/parent/stories", data={"story_id": "phare", "action": "valider"}).status_code == 400


def test_parent_recordings_replace_the_music_box(ctx, tmp_path):
    client, store, _ = ctx
    setup_pin(client)
    sent = client.post("/parent/music", data={"title": "Dodo de papa"},
                       files={"audio": ("dodo.mp3", b"ID3fake-mp3", "audio/mpeg")})
    assert sent.status_code == 200 and "Dodo de papa" in sent.text
    [(recording_id, title)] = store.recordings()
    assert (tmp_path / "music" / recording_id).read_bytes() == b"ID3fake-mp3"
    assert client.get(f"/music/{recording_id}").content == b"ID3fake-mp3"
    from cubekid_service import music
    assert music.pick([r for r, _ in store.recordings()], random.Random(0)) == recording_id

    client.post("/parent/music/remove", data={"recording_id": recording_id})
    assert store.recordings() == [] and not (tmp_path / "music" / recording_id).exists()


@pytest.mark.parametrize("title,filename,data", [
    ("", "a.mp3", b"x"), ("Ok", "a.exe", b"x"), ("Ok", "a.mp3", b""), ("<b>", "a.mp3", b"x")])
def test_bad_recordings_are_refused(ctx, title, filename, data):
    client, store, _ = ctx
    setup_pin(client)
    sent = client.post("/parent/music", data={"title": title}, files={"audio": (filename, data, "audio/mpeg")})
    assert sent.status_code in (400, 422) and store.recordings() == []


def test_erase_removes_the_recordings_too(ctx, tmp_path):
    client, store, _ = ctx
    setup_pin(client)
    client.post("/parent/music", data={"title": "Chanson"}, files={"audio": ("c.ogg", b"OggS", "audio/ogg")})
    client.post("/parent/erase", data={"confirm": "EFFACER"})
    assert store.recordings() == [] and list((tmp_path / "music").iterdir()) == []


def test_recordings_need_the_parent_session(ctx):
    client, store, _ = ctx
    client.post("/parent/music", data={"title": "X"}, files={"audio": ("x.mp3", b"x", "audio/mpeg")})
    assert store.recordings() == []


def test_parent_keeps_the_wifi_networks_the_box_learns(ctx):
    client = ctx[0]
    setup_pin(client)
    client.post("/parent/wifi", data={"ssid": "Box-Mamie", "password": "secret123", "place": "Chez mamie"})
    client.post("/parent/wifi", data={"ssid": "Gite", "password": ""})
    page = client.get("/parent").text
    assert "Chez mamie" in page and "Box-Mamie" in page and "secret123" not in page
    assert client.get("/box/wifi").text == "Box-Mamie\tsecret123\nGite\t\n"
    assert client.post("/parent/wifi", data={"ssid": "X", "password": "court"}).status_code == 400
    assert client.post("/parent/wifi", data={"ssid": "a\tb", "password": "secret123"}).status_code == 400
    client.post("/parent/wifi/remove", data={"ssid": "Gite"})
    assert client.get("/box/wifi").text == "Box-Mamie\tsecret123\n"


def test_wifi_needs_the_parent_pin(ctx):
    client = ctx[0]
    setup_pin(client)
    client.cookies.clear()
    client.post("/parent/wifi", data={"ssid": "Intrus", "password": "secret123"})
    assert client.get("/box/wifi").text == ""


def test_health_says_it_is_the_cubekid_service(ctx):
    assert ctx[0].get("/health").json()["service"] == "cubekid"


def test_parent_fills_in_the_rest_of_the_profile(ctx):
    client, store, _ = ctx
    setup_pin(client)
    client.post("/parent/details", data={"age": "8", "likes": "les dinosaures,  dessiner, dessiner",
                                         "friends": "Lina, Sacha", "teacher": "Mme Martin",
                                         "family": "papa, maman, Léo le petit frère", "fears": "le noir"})
    child = store.get_child()
    assert (child.age, child.likes, child.friends, child.teacher) == (8, ("les dinosaures", "dessiner"),
                                                                       ("Lina", "Sacha"), "Mme Martin")
    assert child.family == ("papa", "maman", "Léo le petit frère") and child.fears == ("le noir",)
    page = client.get("/parent").text
    assert "Ce que la boîte saura" in page and "Sujets à éviter : le noir." in page
    assert "pas encore utilisé par la boîte : l&#39;âge, les goûts" in page


@pytest.mark.parametrize("data", [
    {"age": "2"}, {"age": "huit"}, {"likes": "<script>"}, {"friends": ", ".join(f"Ami{i}" for i in range(13))},
    {"teacher": "x" * 31},
])
def test_bad_profile_details_are_refused(ctx, data):
    client, store, _ = ctx
    setup_pin(client)
    assert client.post("/parent/details", data=data).status_code == 400
    assert store.get_child().age == 0 and store.get_child().likes == ()


def test_details_need_the_parent_code(ctx):
    client, store, _ = ctx
    client.post("/parent/details", data={"age": "8"})
    assert store.get_child().age == 0


def test_erase_also_clears_the_profile_details(ctx):
    client, store, _ = ctx
    setup_pin(client)
    store.set_details(8, ["le foot"], [], "", [], ["les orages"])
    client.post("/parent/erase", data={"confirm": "EFFACER"})
    assert store.get_child().age == 0 and store.get_child().fears == ()


def test_card_pictures_are_shown_to_the_parent_only(ctx):
    client, _, _ = ctx
    assert client.get("/parent/cards/animal-loup.svg", follow_redirects=False).status_code == 303
    setup_pin(client)
    picture = client.get("/parent/cards/animal-loup.svg")
    assert picture.status_code == 200 and picture.headers["content-type"].startswith("image/svg+xml")
    assert client.get("/parent/cards/../store.svg", follow_redirects=False).status_code in (303, 404)
    page = client.get("/parent?carte=marchande-ballon").text
    assert "Atelier déguisement" in page and "La marchande" in page
    assert '<option value="marchande-ballon" selected>' in page


def test_store_adds_the_new_profile_columns_to_an_old_database(tmp_path):
    import sqlite3

    from cubekid_service.store import Store

    path = tmp_path / "old.sqlite3"
    db = sqlite3.connect(path)
    db.execute("CREATE TABLE child (id INTEGER PRIMARY KEY CHECK (id = 1), name TEXT NOT NULL DEFAULT '', "
               "level TEXT NOT NULL DEFAULT 'CP')")
    db.execute("INSERT INTO child (id, name, level) VALUES (1, 'Emma', 'CE2')")
    db.commit()
    db.close()
    child = Store(path).get_child()
    assert (child.name, child.level, child.age, child.likes) == ("Emma", "CE2", 0, ())
