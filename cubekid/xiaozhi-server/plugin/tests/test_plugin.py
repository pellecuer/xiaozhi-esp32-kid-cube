import asyncio
import enum
import json
import sys
import types
from pathlib import Path

import httpx
import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cubekid_plugin as plugin  # noqa: E402


def run(coro):
    return asyncio.run(coro)


@pytest.mark.parametrize("msg,expected", [
    ({"event": "button", "button": "jeu"}, {"event": "button", "button": "jeu"}),
    ({"event": "card", "uid": "04a1b2c3d4"}, {"event": "card", "uid": "04A1B2C3D4"}),
    ({"event": "button", "button": "parle"}, None),
    ({"event": "card", "uid": "../../etc"}, None),
    ({"event": "card"}, None),
    ({"event": "other"}, None),
])
def test_validate(msg, expected):
    assert plugin.validate(msg) == expected


def test_service_reply_is_passed_through():
    def handler(request):
        assert json.loads(request.content) == {"device_id": "aa:bb", "event": "button", "button": "jeu"}
        return httpx.Response(200, json={"say": "Ta mission s'imprime.", "emotion": "happy"})

    client = httpx.AsyncClient(transport=httpx.MockTransport(handler))
    reply = run(plugin.ask_service("aa:bb", {"event": "button", "button": "jeu"}, client))
    assert reply["say"] == "Ta mission s'imprime."


@pytest.mark.parametrize("response", [httpx.Response(500), httpx.Response(200, json={"say": ""})])
def test_service_failure_gives_a_short_offline_sentence(response):
    client = httpx.AsyncClient(transport=httpx.MockTransport(lambda request: response))
    reply = run(plugin.ask_service("", {"event": "button", "button": "jeu"}, client))
    assert reply["say"] == plugin.OFFLINE_SENTENCE
    assert reply["leds"] == "erreur"


def test_install_registers_the_handler_once(monkeypatch):
    registry_module = types.ModuleType("core.handle.textMessageHandlerRegistry")

    class Kind(enum.Enum):
        PING = "ping"

    class Ping:
        message_type = Kind.PING

    class Registry:
        def __init__(self):
            self._handlers = {}
            self._register_default_handlers()

        def _register_default_handlers(self):
            self.register_handler(Ping())

        def register_handler(self, handler):
            self._handlers[handler.message_type.value] = handler

    registry_module.TextMessageHandlerRegistry = Registry

    class LLMProvider:
        def response(self, session_id, dialogue):
            yield from ["Un. ", "Deux. Trois. ", "Quatre."]

        def response_with_functions(self, session_id, dialogue, functions=None):
            yield from [("Un. Deux. Trois. Quatre.", None)]

    llm_module = types.ModuleType("core.providers.llm.openai.openai")
    llm_module.LLMProvider = LLMProvider
    for name in ("core", "core.handle", "core.providers", "core.providers.llm", "core.providers.llm.openai"):
        monkeypatch.setitem(sys.modules, name, types.ModuleType(name))
    monkeypatch.setitem(sys.modules, "core.handle.textMessageHandlerRegistry", registry_module)
    monkeypatch.setitem(sys.modules, "core.providers.llm.openai.openai", llm_module)

    plugin.install()
    plugin.install()
    handlers = Registry()._handlers
    assert set(handlers) == {"ping", "cubekid"}
    assert isinstance(handlers["cubekid"], plugin.CubekidMessageHandler)
    assert "".join(LLMProvider().response("s", [])) == "Un. Deux. Trois."
    assert list(LLMProvider().response_with_functions("s", [])) == [("Un. Deux. Trois.", None)]


@pytest.mark.parametrize("chunks,expected", [
    (["Bonjour", " ! Trois", " plus quatre", " font 7. ", "Bravo. Encore ?"], "Bonjour ! Trois plus quatre font 7. Bravo."),
    (["Il fait 3.5 degrés. ", "Oui. ", "Non."], "Il fait 3.5 degrés. Oui. Non."),
    (["Court."], "Court."),
])
def test_cap_sentences_on_plain_streams(chunks, expected):
    assert "".join(plugin.cap_sentences(iter(chunks), with_tools=False)) == expected


def test_cap_sentences_keeps_tool_calls_and_dict_chunks():
    tool = [{"id": "1"}]
    stream = iter([(None, tool), ({"content": "A. B. C. D."}), ("E.", None)])
    out = list(plugin.cap_sentences(stream, with_tools=True))
    assert out == [(None, tool), {"content": "A. B. C."}]


def test_cap_closes_the_upstream_stream():
    closed = []

    def gen():
        try:
            yield from ["Un. Deux. Trois. Quatre. ", "Cinq."]
        finally:
            closed.append(True)

    list(plugin.cap_sentences(gen(), with_tools=False))
    assert closed == [True]


def test_speak_puts_the_box_in_speaking_state_before_the_audio(monkeypatch):
    events = []

    async def send_tts_message(conn, state, text=None, sentence_id=None):
        events.append(("tts", state))

    audio_module = types.ModuleType("core.handle.sendAudioHandle")
    audio_module.send_tts_message = send_tts_message
    dto_module = types.ModuleType("core.providers.tts.dto.dto")
    dto_module.ContentType = enum.Enum("ContentType", "TEXT FILE ACTION")
    dto_module.SentenceType = enum.Enum("SentenceType", "FIRST MIDDLE LAST")
    dto_module.TTSMessageDTO = lambda **kwargs: kwargs
    for name in ("core", "core.handle", "core.providers", "core.providers.tts", "core.providers.tts.dto"):
        monkeypatch.setitem(sys.modules, name, types.ModuleType(name))
    monkeypatch.setitem(sys.modules, "core.handle.sendAudioHandle", audio_module)
    monkeypatch.setitem(sys.modules, "core.providers.tts.dto.dto", dto_module)

    class Websocket:
        async def send(self, text):
            events.append(("ws", json.loads(text)["type"]))

    class Tts:
        def __init__(self):
            self.tts_text_queue = types.SimpleNamespace(put=lambda dto: events.append(("queue", dto["sentence_type"].name)))

        def store_tts_text(self, sentence_id, text):
            pass

        def tts_one_sentence(self, conn, content_type, content_detail):
            events.append(("sentence", content_detail))

    conn = types.SimpleNamespace(websocket=Websocket(), tts=Tts(), session_id="s", client_abort=True,
                                 client_is_speaking=False, logger=None)
    run(plugin.speak(conn, "Il était une fois. Fin.", "relaxed"))
    assert events == [("ws", "llm"), ("tts", "start"), ("queue", "FIRST"), ("sentence", "Il était une fois。 Fin."),
                      ("queue", "LAST")]
    events.clear()
    run(plugin.speak(conn, "Bonne nuit.", "relaxed", "/tmp/berceuse.wav"))
    assert [e for e in events if e[0] == "queue"] == [("queue", "FIRST"), ("queue", "MIDDLE"), ("queue", "LAST")]
    assert conn.client_is_speaking and not conn.client_abort


def test_handler_sends_name_and_volume_once_per_connection(monkeypatch):
    calls, spoken = [], []

    async def ask_service(device_id, event):
        return {"say": "Bonjour.", "name": "Emma", "volume": 85}

    async def call_box_tool(conn, tool, arguments):
        calls.append((tool, arguments))

    async def speak(conn, text, emotion, music_file=None):
        spoken.append(text)

    monkeypatch.setattr(plugin, "ask_service", ask_service)
    monkeypatch.setattr(plugin, "call_box_tool", call_box_tool)
    monkeypatch.setattr(plugin, "speak", speak)
    conn = types.SimpleNamespace(device_id="box", logger=None)
    event = {"type": "cubekid", "event": "button", "button": "jeu"}
    run(plugin.CubekidMessageHandler().handle(conn, event))
    run(plugin.CubekidMessageHandler().handle(conn, event))
    assert calls == [("self.cubekid.show_name", {"name": "Emma"}), ("self.cubekid.set_volume", {"volume": 85})]
    assert spoken == ["Bonjour.", "Bonjour."]


def test_full_stops_become_cut_marks():
    assert plugin.for_tts(" Il pleut. Il fait 3.5 degrés... Fin. ") == "Il pleut。 Il fait 3.5 degrés... Fin."


def test_lullaby_is_downloaded_once_and_cached(tmp_path, monkeypatch):
    monkeypatch.setattr(plugin, "MUSIC_CACHE", tmp_path)
    asked = []

    def answer(request):
        asked.append(str(request.url))
        return httpx.Response(200, content=b"RIFFwav")

    client = httpx.AsyncClient(transport=httpx.MockTransport(answer))
    path = run(plugin.fetch_music("clair-de-la-lune", client))
    assert path == str(tmp_path / "clair-de-la-lune.wav") and Path(path).read_bytes() == b"RIFFwav"
    assert run(plugin.fetch_music("clair-de-la-lune", client)) == path
    assert asked == ["http://cubekid-service:8090/music/clair-de-la-lune"]
    assert run(plugin.fetch_music("parent-0123456789ab.mp3", client)).endswith("parent-0123456789ab.mp3")


@pytest.mark.parametrize("music_id", ["../etc/passwd", "a/b", "x.exe", "", None])
def test_strange_music_ids_are_not_fetched(music_id):
    client = httpx.AsyncClient(transport=httpx.MockTransport(lambda r: pytest.fail("fetched")))
    assert run(plugin.fetch_music(music_id, client)) is None


def test_missing_music_is_skipped(tmp_path, monkeypatch):
    monkeypatch.setattr(plugin, "MUSIC_CACHE", tmp_path)
    client = httpx.AsyncClient(transport=httpx.MockTransport(lambda r: httpx.Response(404)))
    assert run(plugin.fetch_music("frere-jacques", client)) is None
