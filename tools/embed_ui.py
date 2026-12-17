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

# App Android nằm sẵn trong firmware: app tự hỏi xe /app-ver và tải /app.apk khi có bản mới hơn.
apk = root / "app-android/build/xe-xich.apk"
ver_f = root / "app-android/build/version.txt"
data = apk.read_bytes() if apk.exists() and ver_f.exists() else b""
ver = int(ver_f.read_text().strip()) if data else 0
rows = ",\n".join(", ".join(f"0x{b:02x}" for b in data[i:i + 20]) for i in range(0, len(data), 20)) or "0"
(root / "firmware/xe_xich/apk_bin.h").write_text(
    "// Tự sinh từ app-android/build/xe-xich.apk bằng tools/embed_ui.py — đừng sửa tay.\n#pragma once\n"
    "#include <stdint.h>\n#include <stddef.h>\n"
    f"static const int APK_VER = {ver};\nstatic const size_t APK_LEN = {len(data)};\n"
    f"static const uint8_t APK_BIN[] = {{\n{rows}\n}};\n")
print(f"apk_bin.h: app phiên bản {ver}, {len(data)} byte")
