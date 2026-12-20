import random
from datetime import datetime

from fastapi.testclient import TestClient

from cubekid_service.alerts import MESSAGES, Rules
from cubekid_service.app import create_app


class FakeSms:
    def __init__(self):
        self.sent = []
        self.ok = True

    def send(self, text):
        self.sent.append(text)
        return self.ok


class Clock:
    def __init__(self):
        self.now = 1000.0

    def __call__(self):
        return self.now


def make(tmp_path, hour=17, sms=None):
    clock, sms = Clock(), sms or FakeSms()
    now = {"t": datetime(2026, 12, 20, hour, 0)}
    app = create_app(db_path=tmp_path / "t.sqlite3", rng=random.Random(1), clock=clock,
                     printer=object(), now=lambda: now["t"], sms=sms, call_rules=Rules())
    return TestClient(app), sms, clock, now


def call(client, kind):
    return client.post("/call", json={"device_id": "box", "kind": kind}).json()


def test_call_sends_one_text_without_first_name(tmp_path):
    client, sms, _, _ = make(tmp_path)
    reply = call(client, "appel")
    assert reply == {"sent": True, "reason": "ok", "say": "J'ai prévenu papa !"}
    assert sms.sent == [MESSAGES["appel"]]


def test_call_waits_between_messages_and_has_a_limit_per_hour(tmp_path):
    client, sms, clock, _ = make(tmp_path)
    assert call(client, "appel")["sent"]
    assert call(client, "appel")["reason"] == "already"
    clock.now += 6 * 60
    assert call(client, "appel")["sent"]
    clock.now += 6 * 60
    assert call(client, "appel")["sent"]
    clock.now += 6 * 60
    assert call(client, "appel")["reason"] == "limit"
    clock.now += 3600
    assert call(client, "appel")["sent"]
    assert len(sms.sent) == 4


def test_call_respects_quiet_hours_but_need_does_not(tmp_path):
    client, sms, _, _ = make(tmp_path, hour=22)
    assert call(client, "appel")["reason"] == "quiet_hours"
    reply = call(client, "besoin")
    assert reply["sent"] and reply["say"] == "J'ai prévenu papa, il arrive !"
    assert sms.sent == [MESSAGES["besoin"]]


def test_need_has_only_a_short_gap(tmp_path):
    client, sms, clock, _ = make(tmp_path)
    assert call(client, "besoin")["sent"]
    assert call(client, "besoin")["reason"] == "already"
    clock.now += 3 * 60
    assert call(client, "besoin")["sent"]


def test_failed_text_is_not_counted(tmp_path):
    sms = FakeSms()
    sms.ok = False
    client, _, _, _ = make(tmp_path, sms=sms)
    assert call(client, "appel")["reason"] == "send_failed"
    sms.ok = True
    assert call(client, "appel")["sent"]


def test_messages_name_nobody():
    for text in MESSAGES.values():
        assert "CubeKid" in text and len(text) < 160


def test_sender_from_env_combines_sms_and_telegram(monkeypatch):
    from cubekid_service import alerts

    monkeypatch.setenv("CUBEKID_SMS_USER", "u")
    monkeypatch.setenv("CUBEKID_SMS_KEY", "k")
    monkeypatch.delenv("CUBEKID_TELEGRAM_TOKEN", raising=False)
    monkeypatch.delenv("CUBEKID_TELEGRAM_CHAT", raising=False)
    assert isinstance(alerts.sender_from_env(), alerts.FreeMobileSms)
    monkeypatch.setenv("CUBEKID_TELEGRAM_TOKEN", "t")
    monkeypatch.setenv("CUBEKID_TELEGRAM_CHAT", "42")
    assert isinstance(alerts.sender_from_env(), alerts.FirstThatWorks)
    monkeypatch.delenv("CUBEKID_SMS_USER")
    assert isinstance(alerts.sender_from_env(), alerts.TelegramBot)


def test_one_message_only_by_the_preferred_way(tmp_path):
    from cubekid_service.alerts import FirstThatWorks

    sms, telegram = FakeSms(), FakeSms()
    choice = {"first": "telegram"}
    client, _, clock, _ = make(tmp_path, sms=FirstThatWorks({"sms": sms, "telegram": telegram}, lambda: choice["first"]))
    assert call(client, "besoin")["sent"] is True
    assert telegram.sent == [MESSAGES["besoin"]] and sms.sent == []
    telegram.ok = False  # Telegram does not answer: the text message goes instead
    clock.now += 600
    assert call(client, "besoin")["sent"] is True
    assert len(telegram.sent) == 2 and sms.sent == [MESSAGES["besoin"]]
    choice["first"] = "sms"
    clock.now += 600
    call(client, "besoin")
    assert len(sms.sent) == 2 and len(telegram.sent) == 2


def test_parent_chooses_the_way(tmp_path):
    client, _, _, _ = make(tmp_path)
    client.post("/parent/setup", data={"pin": "2468", "pin2": "2468"})
    assert 'value="telegram" selected' in client.get("/parent").text
    client.post("/parent/alert-channel", data={"channel": "sms"})
    assert 'value="sms" selected' in client.get("/parent").text
    assert client.post("/parent/alert-channel", data={"channel": "pigeon"}).status_code == 400

def test_telegram_bot_posts_to_the_chat(monkeypatch):
    from cubekid_service import alerts

    seen = {}

    class Answer:
        status = 200

        def __enter__(self):
            return self

        def __exit__(self, *a):
            return False

    def fake_urlopen(request, timeout):
        seen["url"], seen["body"] = request.full_url, request.data
        return Answer()

    monkeypatch.setattr(alerts.urllib.request, "urlopen", fake_urlopen)
    assert alerts.TelegramBot("TOKEN", "42").send("coucou")
    assert seen["url"] == "https://api.telegram.org/botTOKEN/sendMessage"
    assert b'"chat_id": "42"' in seen["body"] and b"coucou" in seen["body"]


def test_maman_cards_reach_maman_with_her_own_rules(tmp_path):
    from cubekid_service.alerts import Contact

    clock, papa, maman = Clock(), FakeSms(), FakeSms()
    app = create_app(db_path=tmp_path / "t.sqlite3", rng=random.Random(1), clock=clock, printer=object(),
                     now=lambda: datetime(2026, 12, 20, 17, 0), sms=papa, call_rules=Rules(),
                     maman=Contact(maman, "maman", feminine=True))
    client = TestClient(app)
    answer = client.post("/call", json={"device_id": "box", "kind": "besoin", "who": "maman"}).json()
    assert answer == {"sent": True, "reason": "ok", "say": "J'ai prévenu maman, elle arrive !"}
    assert maman.sent == [MESSAGES["besoin"]] and papa.sent == []
    again = client.post("/call", json={"device_id": "box", "kind": "besoin", "who": "maman"}).json()
    assert again["say"] == "Maman est prévenue, elle arrive."
    assert call(client, "besoin")["sent"] is True  # papa is counted apart
    assert client.post("/call", json={"device_id": "box", "kind": "appel", "who": "tata"}).status_code == 422


def test_maman_not_set_up_is_said_kindly(tmp_path):
    from cubekid_service.alerts import Contact

    app = create_app(db_path=tmp_path / "t.sqlite3", rng=random.Random(1), clock=Clock(), printer=object(),
                     now=lambda: datetime(2026, 12, 20, 17, 0), sms=FakeSms(), call_rules=Rules(),
                     maman=Contact(None, "maman", feminine=True))
    answer = TestClient(app).post("/call", json={"device_id": "box", "kind": "appel", "who": "maman"}).json()
    assert answer["reason"] == "not_configured" and answer["say"] == "Je ne sais pas encore joindre maman. Va la chercher !"
