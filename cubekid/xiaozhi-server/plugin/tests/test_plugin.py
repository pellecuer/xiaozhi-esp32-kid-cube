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
    for name in ("core", "core.handle"):
        monkeypatch.setitem(sys.modules, name, types.ModuleType(name))
    monkeypatch.setitem(sys.modules, "core.handle.textMessageHandlerRegistry", registry_module)

    plugin.install()
    plugin.install()
    handlers = Registry()._handlers
    assert set(handlers) == {"ping", "cubekid"}
    assert isinstance(handlers["cubekid"], plugin.CubekidMessageHandler)
