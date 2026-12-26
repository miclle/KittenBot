# Keep the firmware build and simulator working directory in native/.
FIRMWARE := arcade snake quickpaw pawdrop sdvideo video
FLASH := $(addprefix flash-,$(FIRMWARE))

# Separate sub-makes share build outputs. Only parallelize inside native/.
.NOTPARALLEL:
.PHONY: build all $(FIRMWARE) test flash $(FLASH) clean help

build:
	$(MAKE) -C native all sdvideo video

all: build

$(FIRMWARE) clean $(FLASH):
	$(MAKE) -C native $@

flash: flash-arcade

# check_sound.py is a helper imported by the game checks.
CHECKS := check.py check_snake.py check_drop.py check_sky.py check_arcade.py \
          check_update.py check_convert_sd.py check_sdvideo.py check_arcade_video.py \
          check_video.py check_video_usb.py

test: build
	@cd native && for check in $(CHECKS); do \
		echo "==> $$check"; \
		uv run --python 3.12 --with unicorn --with pyusb python "$$check" || exit 1; \
	done

help:
	@echo 'make build       Build all six UF2 images (default)'
	@echo 'make <target>    Build one image: $(FIRMWARE)'
	@echo 'make test        Build and run all offline checks'
	@echo 'make flash       Build and install Arcade over USB (macOS)'
	@echo 'make flash-<target>  Build and install one image (macOS)'
	@echo 'make clean       Remove intermediate files, keeping UF2 images'
