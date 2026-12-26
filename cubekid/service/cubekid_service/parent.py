"""Parent app: plain HTML pages on the home network, behind a parent PIN.

Everything about the child is entered here by the parent, never inferred from what the child says.
"""

from __future__ import annotations

import hashlib
import hmac
import re
import secrets
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

from fastapi import APIRouter, File, Form, Request, UploadFile
from fastapi.responses import FileResponse, HTMLResponse, RedirectResponse
from fastapi.templating import Jinja2Templates

from . import music
from .catalog import CONTENT_DIR, FAMILIES, Card
from .guides import Guide, load_guides
from .printing import Printer, PrintError
from .stories import load_library, tell
from .store import LEVELS, Child, Store

TEMPLATES = Jinja2Templates(directory=str(Path(__file__).parent / "templates"))
COOKIE = "cubekid_parent"
SESSION_SECONDS = 2 * 3600
MAX_FAILURES = 5
LOCK_SECONDS = 60

_PIN = re.compile(r"^\d{4,8}$")
_NAME = re.compile(r"^[A-Za-zÀ-ÖØ-öø-ÿ' -]{1,30}$")
_HOUR = re.compile(r"^([01]\d|2[0-3]):[0-5]\d$")
_UID = re.compile(r"^[0-9A-Fa-f]{8,20}$")
_TITLE = re.compile(r"^[\w' ,.!?-]{1,40}$")
_ITEM = re.compile(r"^[\w'’ .-]{1,30}$")
MAX_ITEMS = 12
CARD_ART = CONTENT_DIR / "card-art"


def split_items(text: str) -> list[str] | None:
    """A comma-separated list typed by the parent, or None if an item is not plain words."""
    items = [" ".join(part.split()) for part in text.replace("\n", ",").split(",")]
    items = list(dict.fromkeys(i for i in items if i))
    if len(items) > MAX_ITEMS or not all(_ITEM.match(i) for i in items):
        return None
    return items


def what_the_box_knows(child: Child) -> dict:
    """The "ce que la boîte saura" box: what the box uses today, and what is only kept for later."""
    used = []
    if child.name:
        used.append(f"Le prénom, {child.name}, dans les phrases et les histoires.")
    if child.doudou:
        used.append(f"Le doudou, {child.doudou}, dans les histoires du soir.")
    used.append(f"Le niveau, {child.level}, pour choisir les missions de maths.")
    kept = [label for label, value in (("l'âge", child.age), ("les goûts", child.likes), ("les amis", child.friends),
                                       ("la maîtresse ou le maître", child.teacher), ("la famille", child.family))
            if value]
    return {"used": used, "kept": kept, "fears": list(child.fears)}


def hash_pin(pin: str) -> str:
    salt = secrets.token_bytes(16)
    digest = hashlib.scrypt(pin.encode(), salt=salt, n=2**14, r=8, p=1)
    return f"{salt.hex()}:{digest.hex()}"


def check_pin(pin: str, stored: str) -> bool:
    if ":" not in stored:
        return False
    salt, digest = stored.split(":", 1)
    candidate = hashlib.scrypt(pin.encode(), salt=bytes.fromhex(salt), n=2**14, r=8, p=1)
    return hmac.compare_digest(candidate.hex(), digest)


@dataclass
class ParentState:
    """In-memory only: sessions, login throttling, and the last card UID the box read."""

    clock: Callable[[], float]
    sessions: dict[str, float] = field(default_factory=dict)
    failures: int = 0
    locked_until: float = 0.0
    last_uid: str | None = None
    lock: threading.Lock = field(default_factory=threading.Lock)

    def open_session(self) -> str:
        token = secrets.token_urlsafe(32)
        with self.lock:
            self.sessions[token] = self.clock() + SESSION_SECONDS
        return token

    def valid(self, token: str | None) -> bool:
        with self.lock:
            expires = self.sessions.get(token or "")
            if expires is None:
                return False
            if expires < self.clock():
                del self.sessions[token]
                return False
            return True

    def close_all(self) -> None:
        with self.lock:
            self.sessions.clear()


def make_router(store: Store, catalog: dict[str, Card], state: ParentState,
                music_dir: Path | None = None, printer: Printer | None = None,
                guides: dict[str, Guide] | None = None) -> APIRouter:
    router = APIRouter(prefix="/parent")
    guides = load_guides() if guides is None else guides

    def page(request: Request, name: str, status: int = 200, **context) -> HTMLResponse:
        return TEMPLATES.TemplateResponse(request, name, context, status_code=status)

    def back(message: str = "") -> RedirectResponse:
        url = "/parent" + (f"?ok={message}" if message else "")
        return RedirectResponse(url, status_code=303)

    def logged_in(request: Request) -> bool:
        return state.valid(request.cookies.get(COOKIE))

    def with_session(response: RedirectResponse) -> RedirectResponse:
        response.set_cookie(COOKIE, state.open_session(), max_age=SESSION_SECONDS, httponly=True,
                            samesite="strict")
        return response

    def dashboard(request: Request, error: str = "", status: int = 200) -> HTMLResponse:
        bindings = store.bindings()
        last_uid = state.last_uid if state.last_uid and state.last_uid not in bindings else None
        stories, _ = load_library()
        validated = store.validated_stories()
        sensitive = [
            {"id": s.id, "title": s.title, "theme": s.theme, "validated": s.id in validated,
             "text": tell(s, store.get_child(), None)}
            for s in stories if s.sensitive
        ]
        child = store.get_child()
        bound = {}
        for uid, card_id in bindings.items():
            bound.setdefault(card_id, []).append(uid)
        families = [(kind, label, [c for c in catalog.values() if c.type == kind]) for kind, label in FAMILIES.items()]
        selected = request.query_params.get("carte", "")
        return page(
            request, "dashboard.html", status, sensitive=sensitive,
            child=child, knows=what_the_box_knows(child), families=[f for f in families if f[2]], bound=bound,
            art={c.id for c in catalog.values() if (CARD_ART / f"{c.id}.svg").is_file()},
            selected=selected if selected in catalog else "",
            levels=LEVELS, catalog=catalog, bindings=bindings,
            last_uid=last_uid, error=error, ok=request.query_params.get("ok", ""),
            guides=list(guides.values()), recordings=store.recordings(), wifi=store.wifi_networks(), tunes=[t.title for t in music.TUNES.values()],
            settings={k: store.get_setting(k) for k in
                      ("prints_per_day", "print_from", "print_until", "max_volume", "alert_channel",
                       "guide_with_sheet")},
        )

    @router.get("", response_class=HTMLResponse)
    def home(request: Request):
        if not store.get_setting("parent_pin"):
            return page(request, "setup.html")
        if not logged_in(request):
            return page(request, "login.html")
        return dashboard(request)

    @router.post("/setup")
    def setup(request: Request, pin: str = Form(...), pin2: str = Form(...)):
        if store.get_setting("parent_pin"):
            return back()
        if not _PIN.match(pin):
            return page(request, "setup.html", 400, error="Le code doit faire de 4 à 8 chiffres.")
        if pin != pin2:
            return page(request, "setup.html", 400, error="Les deux codes ne sont pas identiques.")
        store.set_setting("parent_pin", hash_pin(pin))
        return with_session(back())

    @router.post("/login")
    def login(request: Request, pin: str = Form(...)):
        now = state.clock()
        if now < state.locked_until:
            return page(request, "login.html", 429, error="Trop d'essais. Réessaie dans une minute.")
        if not check_pin(pin, store.get_setting("parent_pin")):
            state.failures += 1
            if state.failures >= MAX_FAILURES:
                state.failures = 0
                state.locked_until = now + LOCK_SECONDS
            return page(request, "login.html", 401, error="Code incorrect.")
        state.failures = 0
        return with_session(back())

    @router.post("/logout")
    def logout():
        response = RedirectResponse("/parent", status_code=303)
        response.delete_cookie(COOKIE)
        return response

    @router.post("/profile")
    def profile(request: Request, name: str = Form(""), level: str = Form(...), doudou: str = Form("")):
        if not logged_in(request):
            return back()
        name, doudou = name.strip(), doudou.strip()
        if (name and not _NAME.match(name)) or (doudou and not _NAME.match(doudou)) or level not in LEVELS:
            return dashboard(request, "Prénom et doudou : lettres seulement, 30 au maximum.", 400)
        store.set_child(name, level, doudou)
        return back("profil")

    @router.post("/details")
    def details(request: Request, age_text: str = Form("", alias="age"), likes: str = Form(""), friends: str = Form(""),
                teacher: str = Form(""), family: str = Form(""), fears: str = Form("")):
        if not logged_in(request):
            return back()
        age_text = age_text.strip()
        age = int(age_text) if age_text.isdigit() else (-1 if age_text else 0)  # 0: not given
        lists = [split_items(text) for text in (likes, friends, family, fears)]
        teacher = " ".join(teacher.split())
        if age and not 3 <= age <= 12:
            return dashboard(request, "Âge : de 3 à 12 ans, ou vide.", 400)
        if any(items is None for items in lists) or (teacher and not _ITEM.match(teacher)):
            return dashboard(request, f"Profil : des mots séparés par des virgules, {MAX_ITEMS} au maximum, "
                                      "30 caractères chacun.", 400)
        likes_, friends_, family_, fears_ = lists
        store.set_details(age, likes_, friends_, teacher, family_, fears_)
        return back("profil")

    @router.get("/cards/{card_id}.svg")
    def card_picture(request: Request, card_id: str):
        path = CARD_ART / f"{card_id}.svg"
        if not logged_in(request) or card_id not in catalog or not path.is_file():
            return back()
        return FileResponse(path, media_type="image/svg+xml")

    @router.post("/prints")
    def prints(request: Request, per_day: int = Form(...), start: str = Form(...), end: str = Form(...)):
        if not logged_in(request):
            return back()
        if not (0 <= per_day <= 10 and _HOUR.match(start) and _HOUR.match(end) and start < end):
            return dashboard(request, "Impressions : de 0 à 10 par jour, et une heure de début avant la fin.", 400)
        store.set_setting("prints_per_day", str(per_day))
        store.set_setting("print_from", start)
        store.set_setting("print_until", end)
        return back("impressions")

    @router.post("/volume")
    def volume(request: Request, max_volume: int = Form(...)):
        if not logged_in(request):
            return back()
        if not 10 <= max_volume <= 100:
            return dashboard(request, "Volume : entre 10 et 100.", 400)
        store.set_setting("max_volume", str(max_volume))
        return back("volume")

    @router.post("/alert-channel")
    def alert_channel(request: Request, channel: str = Form(...)):
        if not logged_in(request):
            return back()
        if channel not in ("telegram", "sms"):
            return dashboard(request, "Choix inconnu.", 400)
        store.set_setting("alert_channel", channel)
        return back("alertes")

    @router.post("/wifi")
    def add_wifi(request: Request, ssid: str = Form(...), password: str = Form(""), place: str = Form("")):
        if not logged_in(request):
            return back()
        ssid, place = ssid.strip(), " ".join(place.split())[:40]
        bad = any(ch in ssid + password for ch in "\t\r\n")
        if not 1 <= len(ssid.encode()) <= 32 or bad:
            return dashboard(request, "Nom du Wi-Fi : 1 à 32 caractères.", 400)
        if password and not 8 <= len(password) <= 63:
            return dashboard(request, "Mot de passe du Wi-Fi : 8 à 63 caractères (ou vide pour un Wi-Fi ouvert).", 400)
        store.add_wifi(ssid, password, place)
        return back("wifi")

    @router.post("/wifi/remove")
    def remove_wifi(request: Request, ssid: str = Form(...)):
        if not logged_in(request):
            return back()
        store.remove_wifi(ssid)
        return back("wifi")

    @router.post("/cards")
    def bind_card(request: Request, uid: str = Form(...), card_id: str = Form(...)):
        if not logged_in(request):
            return back()
        uid = uid.strip().replace(":", "").replace(" ", "")
        if not _UID.match(uid) or card_id not in catalog:
            return dashboard(request, "Carte : numéro (UID) en hexadécimal, de 8 à 20 caractères.", 400)
        store.bind_uid(uid, card_id)
        return back("carte")

    @router.post("/cards/remove")
    def unbind_card(request: Request, uid: str = Form(...)):
        if not logged_in(request):
            return back()
        store.unbind_uid(uid)
        return back("carte")

    @router.post("/stories")
    def validate_story(request: Request, story_id: str = Form(...), action: str = Form(...)):
        if not logged_in(request):
            return back()
        stories, _ = load_library()
        if story_id not in {s.id for s in stories if s.sensitive} or action not in ("valider", "retirer"):
            return dashboard(request, "Histoire inconnue.", 400)
        validated = store.validated_stories()
        if action == "valider":
            validated.add(story_id)
        else:
            validated.discard(story_id)
        store.set_setting("validated_stories", ",".join(sorted(validated)))
        return back("histoire")

    @router.post("/music")
    async def add_recording(request: Request, title: str = Form(...), audio: UploadFile = File(...)):
        if not logged_in(request):
            return back()
        title = title.strip()
        suffix = Path(audio.filename or "").suffix.lower()
        if not _TITLE.match(title):
            return dashboard(request, "Berceuse : un titre de 1 à 40 caractères.", 400)
        if suffix not in music.AUDIO_TYPES or music_dir is None:
            return dashboard(request, "Berceuse : un fichier .mp3, .wav, .m4a ou .ogg.", 400)
        data = await audio.read(music.MAX_RECORDING_BYTES + 1)
        if not data or len(data) > music.MAX_RECORDING_BYTES:
            return dashboard(request, "Berceuse : le fichier doit faire moins de 15 Mo.", 400)
        recording_id = music.new_recording_id(suffix)
        music_dir.mkdir(parents=True, exist_ok=True)
        (music_dir / recording_id).write_bytes(data)
        store.add_recording(recording_id, title)
        return back("berceuse")

    @router.post("/music/remove")
    def remove_recording(request: Request, recording_id: str = Form(...)):
        if not logged_in(request):
            return back()
        if music.is_recording_id(recording_id) and music_dir is not None:
            (music_dir / recording_id).unlink(missing_ok=True)
        store.remove_recording(recording_id)
        return back("berceuse")

    @router.get("/guides/{guide_id}.pdf")
    def guide_pdf(request: Request, guide_id: str):
        if not logged_in(request) or guide_id not in guides:
            return back()
        guide = guides[guide_id]
        # inline: the phone or PC opens it, and prints it from there if the parent wants
        return FileResponse(guide.pdf, media_type="application/pdf", filename=f"fiche-adulte-{guide.id}.pdf",
                            content_disposition_type="inline")

    @router.get("/guides/{guide_id}.png")
    def guide_thumbnail(request: Request, guide_id: str):
        if not logged_in(request) or guide_id not in guides or not guides[guide_id].thumbnail.is_file():
            return back()
        return FileResponse(guides[guide_id].thumbnail, media_type="image/png")

    @router.post("/guides/print")
    def print_guide(request: Request, guide_id: str = Form(...)):
        if not logged_in(request):
            return back()
        if guide_id not in guides or printer is None:
            return dashboard(request, "Fiche adulte inconnue.", 400)
        guide = guides[guide_id]
        try:
            # asked by the parent: it does not count in the child's prints of the day
            printer.print_pdf(guide.pdf.read_bytes(), f"Fiche adulte - {guide.title}")
        except PrintError:
            return dashboard(request, "L'imprimante ne répond pas. Ouvre la fiche et imprime-la depuis ton téléphone.", 502)
        return back("fiche")

    @router.post("/guides/with-sheet")
    def guide_with_sheet(request: Request, enabled: str = Form("")):
        if not logged_in(request):
            return back()
        store.set_setting("guide_with_sheet", "1" if enabled else "0")
        return back("fiche")

    @router.post("/erase")
    def erase(request: Request, confirm: str = Form("")):
        if not logged_in(request):
            return back()
        if confirm.strip().upper() != "EFFACER":
            return dashboard(request, "Pour tout effacer, tape EFFACER dans la case.", 400)
        if music_dir is not None:
            for recording_id, _ in store.recordings():
                if music.is_recording_id(recording_id):
                    (music_dir / recording_id).unlink(missing_ok=True)
        store.erase_all()
        state.close_all()
        state.last_uid = None
        response = RedirectResponse("/parent", status_code=303)
        response.delete_cookie(COOKIE)
        return response

    return router
