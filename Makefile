# arduino-cli: ~/.local/bin/arduino-cli · core esp32:esp32 · thư viện WebSockets (links2004)
FQBN ?= esp32:esp32:nologo_esp32c3_super_mini
PORT ?= /dev/ttyACM0
SKETCH = firmware/xe_xich

ui:
	python3 tools/embed_ui.py
build: ui
	limited arduino-cli compile --fqbn $(FQBN) --jobs 7 --output-dir build $(SKETCH)
upload: build
	arduino-cli upload --fqbn $(FQBN) -p $(PORT) --input-dir build $(SKETCH)
monitor:
	arduino-cli monitor -p $(PORT) -c baudrate=115200
setup:
	arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
	arduino-cli core update-index && arduino-cli core install esp32:esp32 && arduino-cli lib install WebSockets
.PHONY: ui build upload monitor setup
