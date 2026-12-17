# arduino-cli: ~/.local/bin/arduino-cli · core esp32:esp32 (≥ 4.0, thư viện BLE có sẵn)
# make BOARD=esp32 → ESP32 thường (DevKit) · make BOARD=cam → ESP32-CAM (AI Thinker)
BOARD ?= c3
ifeq ($(BOARD),cam)
# ESP32-CAM: phân vùng có OTA (2 × 1.9 MB) để nạp qua Wi-Fi. Lần đầu đổi sang phân vùng này phải nạp bằng dây.
FQBN ?= esp32:esp32:esp32cam:PartitionScheme=min_spiffs
PORT ?= /dev/ttyUSB0
EXTRA = --build-property compiler.cpp.extra_flags=-DXE_BOARD_CAM
else ifeq ($(BOARD),esp32)
FQBN ?= esp32:esp32:esp32
PORT ?= /dev/ttyUSB0
else
FQBN ?= esp32:esp32:nologo_esp32c3_super_mini
PORT ?= /dev/ttyACM0
endif
SKETCH = firmware/xe_xich

build:
	$(if $(filter cam,$(BOARD)),-limited app-android/build.sh)
	python3 tools/embed_ui.py
	limited arduino-cli compile --fqbn $(FQBN) --jobs 7 $(EXTRA) --output-dir build/$(BOARD) $(SKETCH)
upload: build
	arduino-cli upload --fqbn $(FQBN) -p $(PORT) --input-dir build/$(BOARD) $(SKETCH)
preview:
	@echo "Xem trước giao diện: http://localhost:8000 · Tailscale: http://$$(tailscale ip -4 2>/dev/null || hostname -I | cut -d' ' -f1):8000 — Ctrl+C để tắt"
	python3 -m http.server 8000 --directory ui
# Nạp qua Wi-Fi (xe đang bật, cùng mạng với máy tính): make ota BOARD=cam [OTA_HOST=192.168.1.151]
OTA_HOST ?= xexich.local
OTA_PASS ?= xexich123
ESPOTA = $(lastword $(wildcard $(HOME)/.arduino15/packages/esp32/hardware/esp32/*/tools/espota.py))
ota: build
	python3 $(ESPOTA) -P 3233 -i $$(ip=$$(getent hosts $(OTA_HOST) | awk '{print $$1; exit}'); echo $${ip:-$(OTA_HOST)}) -a $(OTA_PASS) -f build/$(BOARD)/$(notdir $(SKETCH)).ino.bin
log:
	curl -s http://$(OTA_HOST)/log
monitor:
	arduino-cli monitor -p $(PORT) -c baudrate=115200
setup:
	arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
	arduino-cli core update-index && arduino-cli core install esp32:esp32
.PHONY: preview build upload ota log monitor setup

# App Android (không cần Gradle) → app-android/build/xe-xich.apk
apk:
	limited app-android/build.sh
