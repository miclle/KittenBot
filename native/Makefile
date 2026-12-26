.PHONY: all snake clean flash
all: ../Arcade.uf2 ../QuickPaw.uf2 ../Snake.uf2 ../PawDrop.uf2
snake: ../Snake.uf2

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

../QuickPaw.uf2: game.bin pack.py
	python3 pack.py $< $@
../Snake.uf2: snake.bin pack.py
	python3 pack.py $< $@

%.elf: %.c game.ld board.h io.h arcade.h sound.h sound.c Makefile $(wildcard usb/*) $(TUSB)/.verified
	arm-none-eabi-gcc $(FLAGS) $< sound.c $(USB) -o $@
%.bin: %.elf
	arm-none-eabi-objcopy -O binary $< $@
.SECONDARY: game.elf game.bin snake.elf snake.bin pawdrop.elf pawdrop.bin
arcade.bin: arcade.elf
clean:
	rm -f game.elf game.bin snake.elf snake.bin pawdrop.elf pawdrop.bin arcade.elf arcade.bin video.elf video.bin clip.bin sdvideo.elf sdvideo.bin

flash: ../Snake.uf2
	python3 flash.py Snake
.PHONY: flash-paw
flash-paw: ../QuickPaw.uf2
	python3 flash.py QuickPaw

.PHONY: drop flash-drop
drop: ../PawDrop.uf2
flash-drop: drop
	python3 flash.py PawDrop
../PawDrop.uf2: pawdrop.bin pack.py
	python3 pack.py $< $@
snake.elf pawdrop.elf: font.h

.PHONY: arcade flash-arcade
arcade: ../Arcade.uf2
flash-arcade: arcade
	python3 flash.py Arcade
../Arcade.uf2: arcade.bin pack.py
	python3 pack.py $< $@
SD_SOURCES = sdio.c movie_file.c player.c pcm.c
VENDOR = -DCFG_TUD_VENDOR=1 -DCFG_TUD_VENDOR_RX_BUFSIZE=0
VENDOR_SRC = $(SRC)/class/vendor/vendor_device.c
GAMES = arcade.c snake.c pawdrop.c game.c sky.c video.c $(SD_SOURCES)
arcade.elf: storage.h player.h pcm.h
arcade.elf: $(GAMES) game.ld board.h io.h arcade.h sound.h sound.c font.h Makefile $(wildcard usb/*) $(TUSB)/.verified
	arm-none-eabi-gcc $(FLAGS) $(VENDOR) -DARCADE $(GAMES) sound.c $(USB) $(VENDOR_SRC) -o $@

.PHONY: video
video: ../Video.uf2
../Video.uf2: video.bin pack.py
	python3 pack.py $< $@
clip.bin: ../Orbit.mp4 video.py
	uv run --python 3.12 --with pillow python video.py pack $< $@
.PHONY: sdvideo
sdvideo: ../SDVideo.uf2
../SDVideo.uf2: sdvideo.bin pack.py
	python3 pack.py $< $@
sdvideo.elf: VIDEO_EXTRA = -DSD_PLAYER $(SD_SOURCES)
sdvideo.elf: $(SD_SOURCES) storage.h player.h pcm.h font.h
video.elf: clip.bin
video.elf sdvideo.elf: video.c game.ld board.h io.h arcade.h sound.h Makefile $(wildcard usb/*) $(TUSB)/.verified
	arm-none-eabi-gcc $(FLAGS) -Wno-unused-function $(VENDOR) \
	    video.c $(VIDEO_EXTRA) $(USB) $(VENDOR_SRC) -o $@
# These files are inputs to the simulator even when a UF2 already exists.
video.bin: video.elf
sdvideo.bin: sdvideo.elf
