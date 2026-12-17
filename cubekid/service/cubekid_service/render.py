"""Sheet -> A4 PDF, through a Jinja2 HTML template and WeasyPrint."""

from __future__ import annotations

from pathlib import Path

from jinja2 import Environment, FileSystemLoader, select_autoescape

from .missions import Sheet

TEMPLATES = Path(__file__).resolve().parents[2] / "content" / "templates"

_env = Environment(loader=FileSystemLoader(TEMPLATES), autoescape=select_autoescape(["html"]))


def sheet_html(sheet: Sheet, name: str = "") -> str:
    return _env.get_template("sheet.html").render(sheet=sheet, name=name)


def sheet_pdf(sheet: Sheet, name: str = "") -> bytes:
    from weasyprint import HTML  # imported here: heavy, and only needed when printing

    return HTML(string=sheet_html(sheet, name), base_url=str(TEMPLATES)).write_pdf()
