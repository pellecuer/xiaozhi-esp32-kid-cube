"""Local SQLite store. Everything the parent enters lives here, and only here.

Nothing is ever derived from what the child says: there is no table for transcripts.
"""

from __future__ import annotations

import sqlite3
from dataclasses import dataclass
from pathlib import Path

LEVELS = ("CP", "CE1", "CE2")

_SCHEMA = """
CREATE TABLE IF NOT EXISTS child (
    id INTEGER PRIMARY KEY CHECK (id = 1),
    name TEXT NOT NULL DEFAULT '',
    doudou TEXT NOT NULL DEFAULT '',
    level TEXT NOT NULL DEFAULT 'CP' CHECK (level IN ('CP', 'CE1', 'CE2')),
    age INTEGER NOT NULL DEFAULT 0,
    likes TEXT NOT NULL DEFAULT '',
    friends TEXT NOT NULL DEFAULT '',
    teacher TEXT NOT NULL DEFAULT '',
    family TEXT NOT NULL DEFAULT '',
    fears TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS card_uid (
    uid TEXT PRIMARY KEY,
    card_id TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS settings (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
-- Lullabies the parent recorded; the audio files live in the music folder, named by id.
CREATE TABLE IF NOT EXISTS recording (
    id TEXT PRIMARY KEY,
    title TEXT NOT NULL
);
-- Wi-Fi networks the box may join (home, grandma's, holidays): entered by the parent, sent to the box
-- on the home network so it can be moved without being flashed again.
CREATE TABLE IF NOT EXISTS wifi (
    ssid TEXT PRIMARY KEY,
    password TEXT NOT NULL DEFAULT '',
    place TEXT NOT NULL DEFAULT ''
);
-- For quotas only: never shown to the child, never used as a score.
CREATE TABLE IF NOT EXISTS print_log (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    day TEXT NOT NULL,
    kind TEXT NOT NULL
);
"""

DEFAULT_SETTINGS = {
    "prints_per_day": "3",
    "print_from": "08:00",
    "print_until": "20:00",
    "max_volume": "70",
    "guide_with_sheet": "0",
    "alert_channel": "telegram",  # papa's cards: "telegram" or "sms" first, the other only if it fails
    "parent_pin": "",  # scrypt hash, see parent.py
    "validated_stories": "",  # comma-separated ids of sensitive stories the parent approved
}


# Lists the parent types in the profile, one item per line in the database.
LIST_FIELDS = ("likes", "friends", "family", "fears")
_NEW_COLUMNS = {"doudou": "TEXT NOT NULL DEFAULT ''", "age": "INTEGER NOT NULL DEFAULT 0",
                **{c: "TEXT NOT NULL DEFAULT ''" for c in ("likes", "friends", "teacher", "family", "fears")}}


@dataclass(frozen=True)
class Child:
    name: str
    level: str
    doudou: str = ""
    age: int = 0  # 0: not given
    likes: tuple[str, ...] = ()  # what the child likes (dinosaurs, drawing...)
    friends: tuple[str, ...] = ()
    teacher: str = ""
    family: tuple[str, ...] = ()  # people at home and around (papi, Léo the little brother...)
    fears: tuple[str, ...] = ()  # subjects stories must leave out


class Store:
    def __init__(self, path: Path | str):
        self._db = sqlite3.connect(str(path), check_same_thread=False)
        self._db.executescript(_SCHEMA)
        columns = {row[1] for row in self._db.execute("PRAGMA table_info(child)")}
        for column, kind in _NEW_COLUMNS.items():  # databases created before these fields
            if column not in columns:
                self._db.execute(f"ALTER TABLE child ADD COLUMN {column} {kind}")
        self._db.execute("INSERT OR IGNORE INTO child (id) VALUES (1)")
        self._db.commit()

    def close(self) -> None:
        self._db.close()

    def get_child(self) -> Child:
        row = self._db.execute("SELECT name, level, doudou, age, likes, friends, teacher, family, fears "
                               "FROM child WHERE id = 1").fetchone()
        name, level, doudou, age, likes, friends, teacher, family, fears = row

        def items(text: str) -> tuple[str, ...]:
            return tuple(line for line in text.split("\n") if line)

        return Child(name=name, level=level, doudou=doudou, age=age, likes=items(likes), friends=items(friends),
                     teacher=teacher, family=items(family), fears=items(fears))

    def set_details(self, age: int, likes: list[str], friends: list[str], teacher: str, family: list[str],
                    fears: list[str]) -> None:
        """The rest of the profile, as the parent typed it. Nothing here comes from the child's words."""
        if not 0 <= age <= 12:
            raise ValueError("age must be between 0 (not given) and 12")

        def text(values: list[str]) -> str:
            return "\n".join(v.strip() for v in values if v.strip())

        self._db.execute("UPDATE child SET age = ?, likes = ?, friends = ?, teacher = ?, family = ?, fears = ? "
                         "WHERE id = 1", (age, text(likes), text(friends), teacher.strip(), text(family), text(fears)))
        self._db.commit()

    def set_child(self, name: str, level: str, doudou: str | None = None) -> None:
        if level not in LEVELS:
            raise ValueError(f"level must be one of {LEVELS}")
        if doudou is None:
            doudou = self.get_child().doudou
        self._db.execute("UPDATE child SET name = ?, level = ?, doudou = ? WHERE id = 1",
                         (name.strip(), level, doudou.strip()))
        self._db.commit()

    def validated_stories(self) -> set[str]:
        return {s for s in self.get_setting("validated_stories").split(",") if s}

    def card_for_uid(self, uid: str) -> str | None:
        row = self._db.execute("SELECT card_id FROM card_uid WHERE uid = ?", (uid.upper(),)).fetchone()
        return row[0] if row else None

    def bind_uid(self, uid: str, card_id: str) -> None:
        self._db.execute(
            "INSERT INTO card_uid (uid, card_id) VALUES (?, ?) "
            "ON CONFLICT(uid) DO UPDATE SET card_id = excluded.card_id",
            (uid.upper(), card_id),
        )
        self._db.commit()

    def bindings(self) -> dict[str, str]:
        """UID -> card id, for every card the parent has registered."""
        return dict(self._db.execute("SELECT uid, card_id FROM card_uid ORDER BY card_id").fetchall())

    def unbind_uid(self, uid: str) -> None:
        self._db.execute("DELETE FROM card_uid WHERE uid = ?", (uid.upper(),))
        self._db.commit()

    def get_setting(self, key: str) -> str:
        row = self._db.execute("SELECT value FROM settings WHERE key = ?", (key,)).fetchone()
        return row[0] if row else DEFAULT_SETTINGS[key]

    def set_setting(self, key: str, value: str) -> None:
        if key not in DEFAULT_SETTINGS:
            raise KeyError(key)
        self._db.execute(
            "INSERT INTO settings (key, value) VALUES (?, ?) "
            "ON CONFLICT(key) DO UPDATE SET value = excluded.value",
            (key, value),
        )
        self._db.commit()

    def prints_on(self, day: str) -> int:
        return self._db.execute("SELECT COUNT(*) FROM print_log WHERE day = ?", (day,)).fetchone()[0]

    def prints_of(self, kind: str) -> int:
        """How many sheets of this kind were ever printed (the shop alternates round prices and carries)."""
        return self._db.execute("SELECT COUNT(*) FROM print_log WHERE kind = ?", (kind,)).fetchone()[0]

    def log_print(self, day: str, kind: str) -> None:
        self._db.execute("INSERT INTO print_log (day, kind) VALUES (?, ?)", (day, kind))
        self._db.commit()

    def recordings(self) -> list[tuple[str, str]]:
        return list(self._db.execute("SELECT id, title FROM recording ORDER BY title"))

    def add_recording(self, recording_id: str, title: str) -> None:
        self._db.execute("INSERT INTO recording (id, title) VALUES (?, ?)", (recording_id, title))
        self._db.commit()

    def remove_recording(self, recording_id: str) -> None:
        self._db.execute("DELETE FROM recording WHERE id = ?", (recording_id,))
        self._db.commit()

    def wifi_networks(self) -> list[tuple[str, str, str]]:
        """(ssid, password, place), in the order the parent added them."""
        return list(self._db.execute("SELECT ssid, password, place FROM wifi ORDER BY rowid"))

    def add_wifi(self, ssid: str, password: str, place: str = "") -> None:
        self._db.execute("INSERT OR REPLACE INTO wifi (ssid, password, place) VALUES (?, ?, ?)", (ssid, password, place))
        self._db.commit()

    def remove_wifi(self, ssid: str) -> None:
        self._db.execute("DELETE FROM wifi WHERE ssid = ?", (ssid,))
        self._db.commit()

    def erase_all(self) -> None:
        """The parent's "tout effacer": back to an empty profile."""
        self._db.executescript("DELETE FROM card_uid; DELETE FROM settings; DELETE FROM print_log; DELETE FROM child; "
                               "DELETE FROM recording;")
        self._db.execute("INSERT INTO child (id) VALUES (1)")
        self._db.commit()
