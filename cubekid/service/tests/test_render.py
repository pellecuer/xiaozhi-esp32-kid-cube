from cubekid_service import missions
from cubekid_service.render import sheet_html, sheet_pdf
from cubekid_service.store import Child


def test_counting_sheet_draws_one_box_per_object():
    reply = missions.counting_mission(6, Child("Léa", "CP"))
    html = sheet_html(reply.sheet, "Léa")
    assert html.count('class="box"') == 6
    assert "Léa" in html


def test_calcul_sheet_lists_the_problems_and_escapes_text():
    sheet = missions.Sheet(kind="calcul", title="Mission <test>", intro="a & b", items=("3 + 4 = ____",))
    html = sheet_html(sheet)
    assert "Mission &lt;test&gt;" in html
    assert "<li>3 + 4 = ____</li>" in html


def test_pdf_is_produced():
    reply = missions.counting_mission(3, Child("", "CE2"))
    pdf = sheet_pdf(reply.sheet)
    assert pdf.startswith(b"%PDF")
