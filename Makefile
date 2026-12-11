# arduino-cli: ~/.local/bin/arduino-cli · core esp32:esp32 (≥ 4.0, thư viện BLE có sẵn)
# make BOARD=esp32 → ESP32 thường (DevKit, cổng thường là /dev/ttyUSB0)
BOARD ?= c3
ifeq ($(BOARD),esp32)
FQBN ?= esp32:esp32:esp32
PORT ?= /dev/ttyUSB0
else
FQBN ?= esp32:esp32:nologo_esp32c3_super_mini
PORT ?= /dev/ttyACM0
endif
SKETCH = firmware/xe_xich

build:
	limited arduino-cli compile --fqbn $(FQBN) --jobs 7 --output-dir build/$(BOARD) $(SKETCH)
upload: build
	arduino-cli upload --fqbn $(FQBN) -p $(PORT) --input-dir build/$(BOARD) $(SKETCH)
preview:
	@echo "Xem trước giao diện: http://localhost:8000 · Tailscale: http://$$(tailscale ip -4 2>/dev/null || hostname -I | cut -d' ' -f1):8000 — Ctrl+C để tắt"
	python3 -m http.server 8000 --directory ui
monitor:
	arduino-cli monitor -p $(PORT) -c baudrate=115200
setup:
	arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
	arduino-cli core update-index && arduino-cli core install esp32:esp32
.PHONY: preview build upload monitor setup
