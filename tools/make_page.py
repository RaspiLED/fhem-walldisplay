#!/usr/bin/env python3
"""Turns firmware/parts/page.html into page.h. Run it after every change of the setup page."""
from pathlib import Path

parts = Path(__file__).resolve().parent.parent / "firmware" / "parts"
html = (parts / "page.html").read_text()
assert ')page"' not in html
(parts / "page.h").write_text(
    "// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n// Made from page.html by tools/make_page.py\n"
    'static const char PAGE[] = R"page(' + html + ')page";\n')
