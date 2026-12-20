import random
from datetime import datetime

from fastapi.testclient import TestClient

from cubekid_service.app import create_app
from cubekid_service.family import PREFIX, PRESETS, mistral_from_xiaozhi_config


class FakeBot:
    def __init__(self):
        self.sent, self.ok, self.pending, self.files = [], True, [], {}

    def download(self, file_id):
        return self.files.get(file_id)

    def send(self, text):
        self.sent.append(text)
        return self.ok

    def updates(self, offset, timeout):
        out = [u for u in self.pending if u["update_id"] >= offset]
        return out


class Clock:
    def __init__(self):
        self.now = 1000.0

    def __call__(self):
        return self.now


def make(tmp_path, hour=17, speak=None):
    clock, bot = Clock(), FakeBot()
    now = {"t": datetime(2026, 12, 20, hour, 0)}
    app = create_app(db_path=tmp_path / "t.sqlite3", rng=random.Random(1), clock=clock, printer=object(),
                     now=lambda: now["t"], family_bot=bot, family_chat="-100", speak=speak or (lambda t: b"RIFF" + t.encode()),
                     family_polling=False, to_wav=lambda ogg: b"RIFF-voice-" + ogg)
    return TestClient(app), bot, clock, now, app


def message(update_id, chat, text, name="Papa", is_bot=False):
    return {"update_id": update_id, "message": {"chat": {"id": chat}, "text": text,
                                                "from": {"first_name": name, "is_bot": is_bot}}}


def send(client, preset):
    return client.post("/family/send", json={"device_id": "box", "preset": preset}).json()




def test_child_sends_only_ready_made_messages(tmp_path):
    client, bot, clock, _, _ = make(tmp_path)
    assert send(client, "je_taime")["sent"] is True
    assert bot.sent == [PREFIX + PRESETS["je_taime"]]
    assert send(client, "anything I want")["reason"] == "unknown"
    assert len(bot.sent) == 1


def test_sending_has_a_gap_and_an_hourly_limit(tmp_path):
    client, bot, clock, _, _ = make(tmp_path)
    assert send(client, "fini")["sent"]
    assert send(client, "fini")["reason"] == "already"
    for _ in range(11):
        clock.now += 30
        assert send(client, "calin")["sent"]
    clock.now += 30
    assert send(client, "calin")["reason"] == "already"


def test_failed_send_is_said_kindly(tmp_path):
    client, bot, _, _, _ = make(tmp_path)
    bot.ok = False
    answer = send(client, "faim")
    assert answer["sent"] is False and answer["reason"] == "send_failed"


def family_of(app):
    return app.state.family


def test_only_the_family_group_reaches_the_box(tmp_path):
    client, bot, _, _, app = make(tmp_path)
    family = family_of(app)
    bot.pending = [message(1, -999, "Coucou de quelqu'un d'autre"), message(2, -100, "Je suis un bot", is_bot=True),
                   message(3, -100, "/start"), message(4, -100, "J'arrive dans 10 minutes, ma puce")]
    family.poll_once()
    first = client.get("/family/next").json()
    assert first["text"] == "J'arrive dans 10 minutes, ma puce" and first["sender"] == "Papa"
    assert first["quiet"] is False and first["voice"] is True
    assert client.get(f"/family/{first['id']}/audio").content.startswith(b"RIFF")
    client.post(f"/family/{first['id']}/done")
    assert client.get("/family/next").json() == {"id": 0}
    family.poll_once()  # the offset moved on: nothing comes twice
    assert client.get("/family/next").json() == {"id": 0}


def test_answers_are_cut_and_forgotten_after_a_day(tmp_path):
    client, bot, clock, _, app = make(tmp_path)
    family = family_of(app)
    family.receive(message(1, -100, "a" * 500))
    assert len(client.get("/family/next").json()["text"]) == 200
    clock.now += 25 * 3600
    assert client.get("/family/next").json() == {"id": 0}


def test_quiet_hours_answer_without_chime(tmp_path):
    client, bot, _, now, app = make(tmp_path, hour=22)
    family_of(app).receive(message(1, -100, "Dors bien"))
    assert client.get("/family/next").json()["quiet"] is True


def test_reads_the_mistral_key_from_the_xiaozhi_config(tmp_path):
    config = tmp_path / ".config.yaml"
    config.write_text("TTS:\n  MistralTTS:\n    type: mistral\n    api_key: abc123\n    voice_id: \"v-1\"  # Marie\n"
                      "  Other:\n    api_key: nope\n")
    assert mistral_from_xiaozhi_config(config) == ("abc123", "v-1")
    config.write_text("TTS:\n  MistralTTS:\n    api_key: <CLE_API_MISTRAL>\n")
    assert mistral_from_xiaozhi_config(config) == ("", "")
    assert mistral_from_xiaozhi_config(tmp_path / "missing") == ("", "")


def test_messages_carry_the_first_name_from_the_parent_app(tmp_path):
    client, bot, _, _, app = make(tmp_path)
    app.state.store.set_child("Emma", "CE2")
    send(client, "fini")
    assert bot.sent == ["Emma (via la boîte) : J'ai fini !"]


def voice(update_id, chat, file_id, duration=8, name="Maman"):
    return {"update_id": update_id, "message": {"chat": {"id": chat}, "voice": {"file_id": file_id, "duration": duration},
                                                "from": {"first_name": name, "is_bot": False}}}


def test_voice_messages_are_played_in_the_family_voice(tmp_path):
    client, bot, _, _, app = make(tmp_path)
    bot.files["f1"] = b"OGG"
    family = app.state.family
    family.receive(voice(1, -100, "f1"))
    family.receive(voice(2, -100, "f2", duration=300))  # too long: left out
    family.receive(voice(3, -999, "f3"))  # another chat: left out
    first = client.get("/family/next").json()
    assert first["kind"] == "voice" and first["sender"] == "Maman" and first["text"] == "" and first["voice"]
    assert client.get(f"/family/{first['id']}/audio").content == b"RIFF-voice-OGG"
    client.post(f"/family/{first['id']}/done")
    assert client.get("/family/next").json() == {"id": 0}


def test_ffmpeg_turns_ogg_into_wav():
    import shutil
    import subprocess

    import pytest

    from cubekid_service.family import ogg_to_wav

    if not shutil.which("ffmpeg"):
        pytest.skip("ffmpeg missing")
    ogg = subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "sine=frequency=440:duration=1",
                          "-c:a", "libopus", "-f", "ogg", "pipe:1"], capture_output=True, check=True).stdout
    wav = ogg_to_wav(ogg)
    assert wav[:4] == b"RIFF" and 30000 < len(wav) < 34000  # 1 s, 16 kHz, 16 bits, mono
    # The box's player needs real sizes and the "data" chunk right after "fmt " (no LIST chunk).
    import struct
    assert struct.unpack("<I", wav[4:8])[0] == len(wav) - 8
    assert wav[36:40] == b"data" and struct.unpack("<I", wav[40:44])[0] == len(wav) - 44
    assert ogg_to_wav(b"not a sound") is None


def test_the_child_writes_to_the_parent_only_and_both_chats_can_answer(monkeypatch):
    from cubekid_service import alerts

    monkeypatch.setenv("CUBEKID_TELEGRAM_TOKEN", "t")
    monkeypatch.setenv("CUBEKID_TELEGRAM_CHAT", "-100")
    monkeypatch.setenv("CUBEKID_TELEGRAM_TO", "42")
    bot, allowed = alerts.telegram_from_env()
    assert bot._chat_id == "42" and allowed == ["42", "-100"]
    monkeypatch.delenv("CUBEKID_SMS_USER", raising=False)
    assert alerts.sender_from_env()._chat_id == "42"  # the call cards too
    monkeypatch.delenv("CUBEKID_TELEGRAM_TO")
    bot, allowed = alerts.telegram_from_env()
    assert bot._chat_id == "-100" and allowed == ["-100"]


def test_answers_from_the_parent_private_chat_reach_the_box(tmp_path):
    from cubekid_service.family import FamilyMessages

    family = FamilyMessages(FakeBot(), ["42", "-100"], Clock(), lambda: datetime(2026, 12, 20, 17, 0))
    family.receive(message(1, 42, "Bravo !"))
    family.receive(message(2, -100, "Bisous"))
    family.receive(message(3, 7, "Intrus"))
    assert family.next()["text"] == "Bravo !"
    assert family.next()["more"] is True  # the box offers "Suivant"
    family.done(family.next()["id"])
    assert family.next()["text"] == "Bisous"
    assert family.next()["more"] is False
    family.done(family.next()["id"])
    assert family.next() is None
