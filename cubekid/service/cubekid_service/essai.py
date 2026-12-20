"""Prints one mission sheet, to try the printer without the box.

    python3 -m cubekid_service.essai --niveau CE1 --carte operation-plus --nom Léa
    python3 -m cubekid_service.essai --niveau CP --carte nombre-7 --pdf fiche.pdf   # no paper
"""

from __future__ import annotations

import argparse
import random
from pathlib import Path

from . import missions
from .catalog import load_catalog
from .printing import CupsPrinter
from .render import sheet_pdf
from .store import LEVELS, Child


def main() -> None:
    catalog = load_catalog()
    parser = argparse.ArgumentParser(description="Imprime une fiche de mission CubeKid.")
    parser.add_argument("--niveau", choices=LEVELS, default="CE2")
    parser.add_argument("--carte", choices=sorted(catalog), help="carte posée avant le bouton Jeu")
    parser.add_argument("--nom", default="")
    parser.add_argument("--imprimante", default="ENVY_Photo_6200", help="nom de la file CUPS (lpstat -v)")
    parser.add_argument("--pdf", type=Path, help="écrire le PDF ici au lieu d'imprimer")
    args = parser.parse_args()

    card = catalog[args.carte] if args.carte else None
    reply = missions.on_button("jeu", card, Child(args.nom, args.niveau), random.Random())
    print(f"La boîte dirait : {reply.say}")
    pdf = sheet_pdf(reply.sheet, args.nom)
    if args.pdf:
        args.pdf.write_bytes(pdf)
        print(f"PDF écrit : {args.pdf}")
    else:
        print(f"Impression envoyée : {CupsPrinter(args.imprimante).print_pdf(pdf, reply.sheet.title)}")


if __name__ == "__main__":
    main()
