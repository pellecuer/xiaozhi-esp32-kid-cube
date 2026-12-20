"""Cards "Appeler papa" and "J'ai besoin de toi": the child decides, the parent gets a text message.

Nothing listens to the child: the box only sends which card was put down. The text message goes to the
parent's own phone through the free Free Mobile option "Notifications par SMS", and/or to a Telegram
chat through a bot (a private chat or a family group, so several parents can get it). The keys stay on
this PC, in cubekid/.env, never in the box. The message carries no first name and nothing about the child.

Parent rules: "appel" only between two hours of the day, with a gap between two messages and a limit per
hour; "besoin" (I need you) is allowed at any hour, with a short gap only, so it cannot be ignored.
"""

from __future__ import annotations

import json
import logging
import os
import threading
import urllib.error
import urllib.parse
import urllib.request
from dataclasses import dataclass
from datetime import datetime
from typing import Callable, Literal, Protocol

log = logging.getLogger("cubekid")

FREE_MOBILE_URL = "https://smsapi.free-mobile.fr/sendmsg"
TELEGRAM_URL = "https://api.telegram.org/bot{token}/sendMessage"
TELEGRAM_FILE_URL = "https://api.telegram.org/bot{token}/getFile?file_id={file_id}"
TELEGRAM_DOWNLOAD_URL = "https://api.telegram.org/file/bot{token}/{path}"
TELEGRAM_UPDATES_URL = "https://api.telegram.org/bot{token}/getUpdates?offset={offset}&timeout={timeout}"

MESSAGES = {
    "appel": "CubeKid : on aimerait te parler.",
    "besoin": "CubeKid : on a besoin de toi, tu peux venir ?",
}


class SmsSender(Protocol):
    def send(self, text: str) -> bool: ...


class FreeMobileSms:
    """Free Mobile "Notifications par SMS": a text to the subscriber's own number."""

    def __init__(self, user: str, key: str, timeout: float = 8.0):
        self._user, self._key, self._timeout = user, key, timeout

    def send(self, text: str) -> bool:
        body = json.dumps({"user": self._user, "pass": self._key, "msg": text}).encode()
        request = urllib.request.Request(FREE_MOBILE_URL, data=body, method="POST",
                                         headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=self._timeout) as answer:
                return answer.status == 200
        except urllib.error.HTTPError as error:
            # 400 missing field, 402 too many messages, 403 option off or wrong key, 500 Free side.
            log.warning("free mobile sms refused: HTTP %s", error.code)
        except OSError as error:
            log.warning("free mobile sms failed: %s", error)
        return False


class TelegramBot:
    """A Telegram bot writes in one chat: the parent's private chat with the bot, or a family group."""

    def __init__(self, token: str, chat_id: str, timeout: float = 8.0):
        self._token, self._chat_id, self._timeout = token, chat_id, timeout

    def send(self, text: str) -> bool:
        body = json.dumps({"chat_id": self._chat_id, "text": text}).encode()
        request = urllib.request.Request(TELEGRAM_URL.format(token=self._token), data=body, method="POST",
                                         headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=self._timeout) as answer:
                return answer.status == 200
        except urllib.error.HTTPError as error:
            # 400 wrong chat id, 401 wrong token, 403 the bot was blocked or left the group.
            log.warning("telegram refused: HTTP %s", error.code)
        except OSError as error:
            log.warning("telegram failed: %s", type(error).__name__)  # the error text may hold the token
        return False

    def updates(self, offset: int, timeout: int) -> list[dict]:
        """New messages seen by the bot (long polling); raises OSError when Telegram cannot be reached."""
        url = TELEGRAM_UPDATES_URL.format(token=self._token, offset=offset, timeout=timeout)
        with urllib.request.urlopen(url, timeout=timeout + 10) as answer:
            result = json.load(answer).get("result", [])
        return result if isinstance(result, list) else []

    def download(self, file_id: str) -> bytes | None:
        """A file sent in the chat (a voice message), at most 5 MB."""
        try:
            url = TELEGRAM_FILE_URL.format(token=self._token, file_id=urllib.parse.quote(file_id))
            with urllib.request.urlopen(url, timeout=self._timeout) as answer:
                info = json.load(answer).get("result", {})
            if not info.get("file_path") or int(info.get("file_size", 0)) > 5_000_000:
                return None
            url = TELEGRAM_DOWNLOAD_URL.format(token=self._token, path=info["file_path"])
            with urllib.request.urlopen(url, timeout=30) as answer:
                return answer.read(5_000_001)[:5_000_000]
        except (OSError, ValueError) as error:
            log.warning("telegram file failed: %s", type(error).__name__)
            return None


class FirstThatWorks:
    """One message only: the way the parent prefers (Telegram by default), and the other one only if the
    first could not send it."""

    def __init__(self, senders: dict[str, SmsSender], first: Callable[[], str] = lambda: "telegram"):
        self._senders, self._first = senders, first

    def send(self, text: str) -> bool:
        preferred = self._first()
        order = sorted(self._senders, key=lambda name: name != preferred)
        return any(self._senders[name].send(text) for name in order)  # any() stops at the first success


def telegram_chats() -> tuple[str, str]:
    """(where the box writes, the family group). CUBEKID_TELEGRAM_TO is the parent's private chat with the
    bot: what the child sends is seen by that parent only. Without it, the box writes in the group."""
    group = os.environ.get("CUBEKID_TELEGRAM_CHAT", "")
    return os.environ.get("CUBEKID_TELEGRAM_TO", "") or group, group


def telegram_from_env() -> tuple[TelegramBot | None, list[str]]:
    """The bot, writing to the parent (or the group), and the chats allowed to write to the box."""
    token = os.environ.get("CUBEKID_TELEGRAM_TOKEN", "")
    to, group = telegram_chats()
    allowed = [c for c in dict.fromkeys([to, group, os.environ.get("CUBEKID_TELEGRAM_TO_MAMAN", "")]) if c]
    return (TelegramBot(token, to) if token and to else None), allowed


def sender_from_env(first: Callable[[], str] = lambda: "telegram") -> SmsSender | None:
    """Papa's cards: Telegram and/or the Free Mobile text, one of them per message (see FirstThatWorks)."""
    env = os.environ.get
    senders: dict[str, SmsSender] = {}
    user, key = env("CUBEKID_SMS_USER", ""), env("CUBEKID_SMS_KEY", "")
    if user and key:
        senders["sms"] = FreeMobileSms(user, key)
    token, chat = env("CUBEKID_TELEGRAM_TOKEN", ""), telegram_chats()[0]
    if token and chat:
        senders["telegram"] = TelegramBot(token, chat)
    if not senders:
        return None
    return next(iter(senders.values())) if len(senders) == 1 else FirstThatWorks(senders, first)


@dataclass(frozen=True)
class Rules:
    call_from: str = "08:00"
    call_until: str = "20:30"
    gap_minutes: float = 5
    per_hour: int = 3
    need_gap_minutes: float = 2

    @classmethod
    def from_env(cls) -> "Rules":
        env = os.environ.get
        return cls(env("CUBEKID_CALL_FROM", cls.call_from), env("CUBEKID_CALL_UNTIL", cls.call_until),
                   float(env("CUBEKID_CALL_GAP_MIN", cls.gap_minutes)), int(env("CUBEKID_CALL_PER_HOUR", cls.per_hour)),
                   float(env("CUBEKID_NEED_GAP_MIN", cls.need_gap_minutes)))


Kind = Literal["appel", "besoin"]
Who = Literal["papa", "maman"]


@dataclass(frozen=True)
class Contact:
    """Who a card calls: how the box names them, and where the message goes."""
    sender: SmsSender | None
    name: str
    feminine: bool = False


class Alerts:
    def __init__(self, sender: SmsSender | None, rules: Rules, clock: Callable[[], float],
                 now: Callable[[], datetime], contact: str = "papa", others: dict[str, Contact] | None = None):
        self._rules, self._clock, self._now = rules, clock, now
        self.contact = contact
        self._contacts = {"papa": Contact(sender, contact), **(others or {})}
        self._sent: list[tuple[float, str, str]] = []  # (clock, kind, who), kept in memory only
        self._lock = threading.Lock()

    def call(self, kind: Kind, who: str = "papa") -> dict:
        contact = self._contacts.get(who) or Contact(None, who, who == "maman")
        name, e = contact.name, ("e" if contact.feminine else "")
        pronoun, him = ("elle", "la") if contact.feminine else ("il", "le")
        if contact.sender is None:
            return {"sent": False, "reason": "not_configured",
                    "say": f"Je ne sais pas encore joindre {name}. Va {him} chercher !"}
        t = self._clock()
        with self._lock:  # the rules count each person on their own
            self._sent = [(s, k, w) for s, k, w in self._sent if t - s < 3600]
            last = max((s for s, _, w in self._sent if w == who), default=None)
            if kind == "besoin":
                if last is not None and t - last < self._rules.need_gap_minutes * 60:
                    return {"sent": False, "reason": "already",
                            "say": f"{name.capitalize()} est prévenu{e}, {pronoun} arrive."}
            else:
                hour = self._now().strftime("%H:%M")
                if not self._rules.call_from <= hour < self._rules.call_until:
                    return {"sent": False, "reason": "quiet_hours", "say": "C'est l'heure calme. On appellera plus tard."}
                if last is not None and t - last < self._rules.gap_minutes * 60:
                    return {"sent": False, "reason": "already", "say": f"{name.capitalize()} a déjà eu ton message."}
                if sum(1 for _, k, w in self._sent if k == "appel" and w == who) >= self._rules.per_hour:
                    return {"sent": False, "reason": "limit", "say": f"{name.capitalize()} a déjà eu ton message."}
            self._sent.append((t, kind, who))
        if not contact.sender.send(MESSAGES[kind]):
            with self._lock:
                self._sent = [(s, k, w) for s, k, w in self._sent if not (s == t and w == who)]
            return {"sent": False, "reason": "send_failed",
                    "say": f"Je n'arrive pas à joindre {name}. Va {him} chercher, c'est plus rapide !"}
        say = f"J'ai prévenu {name}, {pronoun} arrive !" if kind == "besoin" else f"J'ai prévenu {name} !"
        return {"sent": True, "reason": "ok", "say": say}


def maman_from_env() -> Contact:
    """The "maman" cards: a Telegram message to her own private chat with the bot (she writes to the
    bot once); the Free Mobile text only reaches the subscriber's phone, so it is not used here."""
    token, chat = os.environ.get("CUBEKID_TELEGRAM_TOKEN", ""), os.environ.get("CUBEKID_TELEGRAM_TO_MAMAN", "")
    return Contact(TelegramBot(token, chat) if token and chat else None,
                   os.environ.get("CUBEKID_CONTACT_NAME_MAMAN", "maman"), feminine=True)
