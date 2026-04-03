PIO ?= pio
ENV ?= esp32dev
PORT ?=

UPLOAD_PORT_ARG := $(if $(PORT),--upload-port $(PORT),)
MONITOR_PORT_ARG := $(if $(PORT),-p $(PORT),)

.PHONY: build upload flash monitor logs clean serial-list check

build:
	$(PIO) run -e $(ENV)

upload:
	$(PIO) run -e $(ENV) -t upload $(UPLOAD_PORT_ARG)

flash: upload

monitor:
	$(PIO) device monitor $(MONITOR_PORT_ARG) -b 115200

logs: monitor

clean:
	$(PIO) run -e $(ENV) -t clean

serial-list:
	$(PIO) device list

check:
	$(PIO) run -e $(ENV)
