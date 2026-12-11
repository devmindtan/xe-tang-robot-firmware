#!/usr/bin/env python3
"""Nén ui/index.html thành firmware/xe_xich/ui_gz.h để ESP32-CAM tự phục vụ giao diện qua Wi-Fi."""
import gzip, pathlib
root = pathlib.Path(__file__).resolve().parent.parent
data = gzip.compress((root / "ui/index.html").read_bytes(), 9, mtime=0)
rows = ",\n".join(", ".join(f"0x{b:02x}" for b in data[i:i + 20]) for i in range(0, len(data), 20))
out = root / "firmware/xe_xich/ui_gz.h"
out.write_text("// Tự sinh từ ui/index.html bằng tools/embed_ui.py — đừng sửa tay.\n#pragma once\n"
               "#include <stdint.h>\n#include <stddef.h>\n"
               f"static const size_t UI_GZ_LEN = {len(data)};\nstatic const uint8_t UI_GZ[] = {{\n{rows}\n}};\n")
print(f"ui_gz.h: {len(data)} byte")
