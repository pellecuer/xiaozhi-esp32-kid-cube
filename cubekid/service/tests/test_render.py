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


def _pages(sheet, name) -> int:
    from weasyprint import HTML

    from cubekid_service.render import TEMPLATES

    return len(HTML(string=sheet_html(sheet, name), base_url=str(TEMPLATES)).render().pages)


def test_every_kind_of_sheet_fits_on_one_page():
    import random

    from cubekid_service import games
    from cubekid_service.catalog import load_catalog

    catalog = load_catalog()
    for level in ("CP", "CE1", "CE2"):
        child = Child("Maëlys-Anne", level)
        sheets = [missions.on_button("jeu", catalog["nombre-10"], child, random.Random(0)).sheet]
        for op in ("+", "-", "x"):
            sheets.append(missions.operation_mission(op, child, random.Random(1)).sheet)
            sheets.append(games.shop(op, child, random.Random(2)).sheet)
            sheets.append(games.shop(op, child, random.Random(2), round_prices=False).sheet)
            for seed in range(3):
                sheets.append(games.secret_code(op, child, random.Random(seed)).sheet)
        from cubekid_service import creations

        for op in ("+", "x"):
            sheets.append(creations.magic_colouring("hiver", child, random.Random(0), op=op).sheet)
        for season in creations.PICTURES:
            sheets.append(creations.magic_colouring(season, Child("Maëlys-Anne", level, "Monsieur Lapin"),
                                                    random.Random(0)).sheet)
        for sheet in sheets:
            assert _pages(sheet, child.name) == 1, (level, sheet.title)
