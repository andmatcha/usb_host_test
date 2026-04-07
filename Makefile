PIO ?= pio

RELEASE_ENV := nucleo_f446re
DEBUG_ENV := nucleo_f446re_debug
MONITOR_SPEED ?= 115200

.PHONY: help build build-debug upload upload-debug clean list info monitor restructure

help:
	@printf '%s\n' \
		'make build          Build release firmware' \
		'make build-debug    Build debug firmware with printf logs' \
		'make upload         Build and upload release firmware' \
		'make upload-debug   Build and upload debug firmware with printf logs' \
		'make clean          Remove PlatformIO build outputs' \
		'make list           Show connected serial devices' \
		'make info           Show ST-Link probe info' \
		'make monitor        Open serial monitor (MONITOR_PORT=/dev/...)' \
		'make restructure    Convert CubeMX output into this PlatformIO layout'

build:
	$(PIO) run -e $(RELEASE_ENV)

build-debug:
	$(PIO) run -e $(DEBUG_ENV)

upload:
	$(PIO) run -e $(RELEASE_ENV) -t upload

upload-debug:
	$(PIO) run -e $(DEBUG_ENV) -t upload

clean:
	$(PIO) run -e $(RELEASE_ENV) -t clean
	$(PIO) run -e $(DEBUG_ENV) -t clean

list:
	$(PIO) device list

info:
	st-info --probe

monitor:
	$(PIO) device monitor --baud $(MONITOR_SPEED)

restructure:
	./restructure.sh
