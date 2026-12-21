import json
import random
from datetime import datetime

import pytest
from fastapi.testclient import TestClient

from cubekid_service.app import create_app, deliver
from cubekid_service.guides import GUIDES_DIR, guide_for_kind, load_guides
from cubekid_service.missions import Reply, Sheet
from cubekid_service.printing import PrintError
from cubekid_service.store import Store


class FakePrinter:
    def __init__(self, fail=False):
        self.jobs = []
        self.fail = fail

    def print_pdf(self, pdf, title):
        if self.fail:
            raise PrintError("offline")
        self.jobs.append((title, pdf[:4]))
        return f"job-{len(self.jobs)}"


@pytest.fixture
def ctx(tmp_path):
    printer = FakePrinter()
    app = create_app(db_path=tmp_path / "g.sqlite3", rng=random.Random(1), clock=lambda: 1000.0, printer=printer,
                     now=lambda: datetime(2026, 12, 21, 10, 0), render=lambda s, n: b"%PDF")
    client = TestClient(app)
    client.post("/parent/setup", data={"pin": "2468", "pin2": "2468"})
    return client, app.state.store, printer


def test_the_three_guides_ship_with_their_pdf_and_thumbnail():
    guides = load_guides()
    assert list(guides) == ["marchande", "cuisine", "code-secret"]
    for guide in guides.values():
        assert guide.pdf.read_bytes()[:4] == b"%PDF"
        assert guide.thumbnail.is_file()
    assert guide_for_kind(guides, "code").id == "code-secret"
    assert guide_for_kind(guides, "boutique").id == "marchande"
    assert guide_for_kind(guides, "calcul") is None


def test_guides_say_nothing_about_scores_or_timers():
    text = (GUIDES_DIR / "source" / "fiches.json").read_text(encoding="utf-8").lower()
    for word in ("score", "note sur", "chrono", "classement", "badge", "série"):
        assert word not in text


def test_a_guide_without_its_pdf_is_left_out(tmp_path):
    (tmp_path / "guides.json").write_text(json.dumps({"guides": [
        {"id": "present", "title": "A"}, {"id": "absent", "title": "B"}, {"id": "../etc", "title": "C"}]}))
    (tmp_path / "present.pdf").write_bytes(b"%PDF")
    assert list(load_guides(tmp_path)) == ["present"]
    assert load_guides(tmp_path / "nowhere") == {}


def test_dashboard_lists_the_guides_and_serves_them(ctx):
    client, _, _ = ctx
    page = client.get("/parent").text
    assert "Fiches adultes" in page and "Le code secret" in page
    pdf = client.get("/parent/guides/marchande.pdf")
    assert pdf.status_code == 200 and pdf.headers["content-type"] == "application/pdf"
    assert pdf.content[:4] == b"%PDF" and pdf.headers["content-disposition"].startswith("inline")
    assert client.get("/parent/guides/cuisine.png").headers["content-type"] == "image/png"


def test_guides_need_the_parent_pin(ctx):
    client, _, _ = ctx
    client.cookies.clear()
    response = client.get("/parent/guides/marchande.pdf", follow_redirects=False)
    assert response.status_code == 303
    assert client.post("/parent/guides/print", data={"guide_id": "marchande"}, follow_redirects=False).status_code == 303


def test_unknown_guide_is_refused(ctx):
    client, _, printer = ctx
    assert client.get("/parent/guides/nope.pdf", follow_redirects=False).status_code == 303
    assert client.post("/parent/guides/print", data={"guide_id": "../x"}).status_code == 400
    assert printer.jobs == []


def test_parent_prints_a_guide_without_using_the_child_quota(ctx):
    client, store, printer = ctx
    assert client.post("/parent/guides/print", data={"guide_id": "cuisine"}).status_code == 200
    assert printer.jobs == [("Fiche adulte - La cuisine", b"%PDF")]
    assert store.prints_on("2026-12-21") == 0


def test_printer_down_says_how_to_print_from_the_phone(ctx):
    client, _, printer = ctx
    printer.fail = True
    response = client.post("/parent/guides/print", data={"guide_id": "cuisine"})
    assert response.status_code == 502 and "téléphone" in response.text


def test_setting_turns_the_guide_on_with_the_sheet(ctx):
    client, store, _ = ctx
    assert store.get_setting("guide_with_sheet") == "0"
    client.post("/parent/guides/with-sheet", data={"enabled": "1"})
    assert store.get_setting("guide_with_sheet") == "1"
    client.post("/parent/guides/with-sheet", data={})
    assert store.get_setting("guide_with_sheet") == "0"


def _reply(kind):
    return Reply(say="Ta mission t'attend.", sheet=Sheet(kind=kind, title="Fiche", intro="", items=()))


@pytest.mark.parametrize("enabled, kind, titles", [
    ("0", "code", ["Fiche"]),
    ("1", "code", ["Fiche", "Fiche adulte - Le code secret"]),
    ("1", "calcul", ["Fiche"]),
])
def test_guide_follows_the_sheet_only_when_the_parent_asked(tmp_path, enabled, kind, titles):
    store, printer = Store(tmp_path / "d.sqlite3"), FakePrinter()
    store.set_setting("guide_with_sheet", enabled)
    deliver(_reply(kind), store, printer, datetime(2026, 12, 21, 10, 0), lambda s, n: b"%PDF", load_guides())
    assert [title for title, _ in printer.jobs] == titles
    assert store.prints_on("2026-12-21") == 1
