#!/usr/bin/env python3
"""Turns firmware/parts/page.html into page.h and into docs/setup/index.html, the same page for setup over USB.
Run it after every change of the setup page or of tools/setup_usb.js."""
import re
from pathlib import Path

root = Path(__file__).resolve().parent.parent
parts = root / "firmware" / "parts"
html = (parts / "page.html").read_text()
assert ')page"' not in html
(parts / "page.h").write_text(
    "// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n// Made from page.html by tools/make_page.py\n"
    'static const char PAGE[] = R"page(' + html + ')page";\n')

usb, n = re.subn(r"/\*io\*/.*?/\*io end\*/", lambda m: (root / "tools" / "setup_usb.js").read_text().strip(), html, flags=re.S)
assert n == 1
# The page may not load or send anything over the network
usb = usb.replace('<meta charset="utf-8">', '<meta charset="utf-8"><!-- SPDX-License-Identifier: GPL-3.0-or-later. Made by tools/make_page.py -->'
                  '<meta http-equiv="Content-Security-Policy" content="default-src \'none\'; script-src \'unsafe-inline\'; style-src \'unsafe-inline\'; form-action \'none\'">', 1)
(root / "docs" / "setup" / "index.html").write_text(usb)
