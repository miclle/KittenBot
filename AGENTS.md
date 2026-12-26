# Repository Guidelines

## Project Structure

- `native/` contains the MeowBit firmware. Start with `arcade.c` for the menu, `game.c` for Quick Paw, and `video.c` for playback. Shared hardware definitions live in `board.h` and `io.h`. USB support lives in `native/usb/`.
- Root-level `boot.py` and `main.py` run the MicroPython edition of Quick Paw from an SD card. `screen_test.py` is a standalone display diagnostic.
- The root also holds flashable `.uf2` images, PNG previews, and the `Orbit.mp4` demo. Store local rollback images in `backup/`. Git ignores this directory and converted `.MBV` movies.

## Build and Development

Run these commands from the repository root with the Arm GNU toolchain and Python 3 installed. The first build downloads TinyUSB 0.18.0 and verifies its checksum.

- `make -C native` builds Arcade, Quick Paw, Snake, and Paw Drop.
- `make -C native sdvideo video` builds both standalone players. The USB demo requires FFmpeg and uses `uv` to run Python with Pillow.
- `make -C native clean` removes intermediate binaries and preserves root-level UF2 images.

## Coding Style

Use four spaces in C and Python, and tabs for Makefile recipes. Follow existing `snake_case` function names and uppercase constants. Keep file-local C helpers `static`. The freestanding GNU11 build treats warnings as errors.

## Testing

Tracked UF2 images can cause Make to skip the `.bin` and `.elf` files required by Unicorn. Build them explicitly before running the menu regression check.

```sh
make -C native arcade.bin game.bin snake.bin pawdrop.bin all
cd native
uv run --with unicorn --python 3.12 python check_arcade.py
```

Run `check.py` for Quick Paw or substitute a focused script such as `check_arcade_video.py` for playback transitions. Add regression cases to the relevant `check_<feature>.py`. Report emulator results and physical device observations separately.

## Commits and Pull Requests

Use short, imperative English subjects such as `fix: prevent a white screen on SD video exit`. Use `feat:` for new behavior. Explain the change and verification in the body.

In pull requests, identify affected firmware images, link related issues when available, and list checks run. Include updated previews for visible changes and rebuild affected UF2 files when shipping firmware. Keep the Chinese README in sync with controls and installation steps.
