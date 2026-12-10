#!/usr/bin/env python3
"""Nhúng ui/index.html vào firmware/xe_xich/ui_html.h (chuỗi PROGMEM). Chạy lại mỗi khi sửa giao diện."""
from pathlib import Path

root = Path(__file__).resolve().parent.parent
html = (root / "ui" / "index.html").read_text(encoding="utf-8")
out = root / "firmware" / "xe_xich" / "ui_html.h"
out.write_text(
    "// TỰ SINH bởi tools/embed_ui.py từ ui/index.html — đừng sửa tay\n#pragma once\n#include <pgmspace.h>\n"
    f'const char UI_HTML[] PROGMEM = R"UIHTML({html})UIHTML";\n',
    encoding="utf-8",
)
print(f"{out.relative_to(root)}: {len(html)} byte")
