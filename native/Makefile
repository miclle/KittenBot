GAMES := arcade quickpaw snake pawdrop
FIRMWARE := $(GAMES) sdvideo video
FLASH := $(addprefix flash-,$(FIRMWARE))
PROGRAMS := arcade game snake pawdrop sdvideo video

.PHONY: all $(FIRMWARE) $(FLASH) clean
all: $(GAMES)
arcade flash-arcade: ../Arcade.uf2
quickpaw flash-quickpaw: ../QuickPaw.uf2
snake flash-snake: ../Snake.uf2
pawdrop flash-pawdrop: ../PawDrop.uf2
sdvideo flash-sdvideo: ../SDVideo.uf2
video flash-video: ../Video.uf2

$(FLASH):
	python3 flash.py $(basename $(notdir $<))

TUSB = .deps/tinyusb-0.18.0
SRC = $(TUSB)/src
DWC = $(SRC)/portable/synopsys/dwc2
USB = usb/update.c usb/runtime.c $(SRC)/tusb.c $(SRC)/common/tusb_fifo.c \
      $(SRC)/device/usbd.c $(SRC)/device/usbd_control.c \
      $(SRC)/class/dfu/dfu_rt_device.c $(DWC)/dwc2_common.c $(DWC)/dcd_dwc2.c
FLAGS = -std=gnu11 -mcpu=cortex-m4 -mthumb -Os -Wall -Wextra -Werror \
        -ffreestanding -nostdlib -ffunction-sections -fdata-sections \
        -Iusb -I$(SRC) -Wl,--gc-sections -T game.ld

$(TUSB)/.verified:
	mkdir -p .deps
	curl -fsSL https://codeload.github.com/hathach/tinyusb/tar.gz/refs/tags/0.18.0 -o .deps/tinyusb.tar.gz
	echo 'e7fa1bd723213749a0362c79eaccc99e84c8adea8f0a63588c4e4812608b7aa9  .deps/tinyusb.tar.gz' | shasum -a 256 -c -
	tar -xzf .deps/tinyusb.tar.gz -C .deps tinyusb-0.18.0/src tinyusb-0.18.0/LICENSE
	touch $@

../Arcade.uf2: arcade.bin
../QuickPaw.uf2: game.bin
../Snake.uf2: snake.bin
../PawDrop.uf2: pawdrop.bin
../SDVideo.uf2: sdvideo.bin
../Video.uf2: video.bin
../Arcade.uf2 ../QuickPaw.uf2 ../Snake.uf2 ../PawDrop.uf2 ../SDVideo.uf2 ../Video.uf2: pack.py
	python3 pack.py $(filter %.bin,$^) $@

# Explicit targets keep simulator inputs available even with tracked UF2 files.
$(addsuffix .bin,$(PROGRAMS)): %.bin: %.elf
	arm-none-eabi-objcopy -O binary $< $@

COMMON := game.ld board.h io.h arcade.h sound.h Makefile $(wildcard usb/*) $(TUSB)/.verified
SD_SOURCES := sdio.c movie_file.c player.c pcm.c
VENDOR := -DCFG_TUD_VENDOR=1 -DCFG_TUD_VENDOR_RX_BUFSIZE=0
VENDOR_SRC := $(SRC)/class/vendor/vendor_device.c
ARCADE_SOURCES := arcade.c snake.c pawdrop.c game.c sky.c video.c $(SD_SOURCES)

game.elf snake.elf pawdrop.elf: %.elf: %.c sound.c $(COMMON)
	arm-none-eabi-gcc $(FLAGS) $< sound.c $(USB) -o $@
snake.elf pawdrop.elf: font.h

arcade.elf: $(ARCADE_SOURCES) sound.c font.h storage.h player.h pcm.h $(COMMON)
	arm-none-eabi-gcc $(FLAGS) $(VENDOR) -DARCADE $(ARCADE_SOURCES) sound.c $(USB) $(VENDOR_SRC) -o $@

clip.bin: ../Orbit.mp4 video.py
	uv run --python 3.12 --with pillow python video.py pack $< $@
video.elf: clip.bin
sdvideo.elf: VIDEO_EXTRA = -DSD_PLAYER $(SD_SOURCES)
sdvideo.elf: $(SD_SOURCES) storage.h player.h pcm.h font.h
video.elf sdvideo.elf: video.c $(COMMON)
	arm-none-eabi-gcc $(FLAGS) -Wno-unused-function $(VENDOR) \
	    video.c $(VIDEO_EXTRA) $(USB) $(VENDOR_SRC) -o $@

# Preserve the original commands for callers running make in native/.
.PHONY: drop flash flash-paw flash-drop
drop: pawdrop
flash: flash-snake
flash-paw: flash-quickpaw
flash-drop: flash-pawdrop

clean:
	rm -f $(addsuffix .elf,$(PROGRAMS)) $(addsuffix .bin,$(PROGRAMS)) clip.bin
