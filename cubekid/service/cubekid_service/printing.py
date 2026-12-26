"""Sending PDFs to the home printer.

The HP ENVY Photo 6200 does not take PDF over IPP (it reads PCLm, PWG raster and URF), so jobs go
through the PC's CUPS, which converts them: `lp -d <queue>`. In Docker, the CUPS socket of the host
is mounted into the container (see cubekid/docker-compose.yml).
"""

from __future__ import annotations

import re
import subprocess
import time
from pathlib import Path
from typing import Protocol


class PrintError(RuntimeError):
    pass


class Printer(Protocol):
    def print_pdf(self, pdf: bytes, title: str) -> str:
        """Sends one job and returns its id. Raises PrintError when it cannot."""


class CupsPrinter:
    def __init__(self, queue: str, timeout: float = 20.0):
        self.queue = queue
        self.timeout = timeout

    def print_pdf(self, pdf: bytes, title: str) -> str:
        command = ["lp", "-d", self.queue, "-t", title, "-o", "media=A4", "-o", "fit-to-page", "-"]
        try:
            result = subprocess.run(command, input=pdf, capture_output=True, timeout=self.timeout, check=False)
        except (OSError, subprocess.TimeoutExpired) as error:
            raise PrintError(str(error)) from error
        if result.returncode != 0:
            raise PrintError(result.stderr.decode(errors="replace").strip() or "lp failed")
        # "request id is ENVY_Photo_6200-12 (1 file(s))"
        output = result.stdout.decode(errors="replace")
        return output.split("request id is ", 1)[-1].split(" ", 1)[0] or "cups"


class FolderPrinter:
    """Writes PDFs to a folder instead of printing: for trying things out without paper."""

    def __init__(self, folder: Path | str):
        self.folder = Path(folder)
        self.folder.mkdir(parents=True, exist_ok=True)

    def print_pdf(self, pdf: bytes, title: str) -> str:
        job_id = time.strftime("%Y%m%d-%H%M%S")
        path = self.folder / f"{job_id}-{re.sub(r'[^\w-]+', '_', title)}.pdf"
        path.write_bytes(pdf)
        return path.name
