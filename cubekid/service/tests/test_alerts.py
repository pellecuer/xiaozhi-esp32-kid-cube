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
