# Repository Guidelines

## Project Structure

- `native/` contains the MeowBit firmware. Start with `arcade.c` for the menu, `game.c` for Quick Paw, and `video.c` for playback. Shared hardware definitions live in `board.h` and `io.h`. USB support lives in `native/usb/`.
- Root-level `boot.py` and `main.py` run the MicroPython edition of Quick Paw from an SD card. `screen_test.py` is a standalone display diagnostic.
- The root also holds flashable `.uf2` images, PNG previews, and the `Orbit.mp4` demo. Store local rollback images in `backup/`. Git ignores this directory and converted `.MBV` movies.

## Build and Development

Run these commands from the repository root with the Arm GNU toolchain and Python 3 installed. The first build downloads TinyUSB 0.18.0 and verifies its checksum.

- `make help` lists root commands. `make build` builds all six UF2 images. Use `make arcade` or `make sdvideo` for a single image.
- `make clean` removes intermediate files and preserves UF2 images.
- On macOS, `make flash` builds and installs Arcade via `dfu-util`. Use `make flash-<target>` for another image. Only flash a device when requested.

## Coding Style

Use four spaces in C and Python, and tabs for Makefile recipes. Follow existing `snake_case` function names and uppercase constants. Keep file-local C helpers `static`. The freestanding GNU11 build treats warnings as errors.

## Testing

Run `make test` from the repository root. Install FFmpeg and uv for this suite and the standalone USB video build. Make prepares the simulator inputs and uv supplies Python dependencies. No hardware is required.

For a focused check, build the relevant image first, then run its script from `native/`. For example, use `make arcade` followed by `cd native && uv run --python 3.12 --with unicorn python check_arcade.py`.

Run `check.py` for Quick Paw or substitute a focused script such as `check_arcade_video.py` for playback transitions. Add regression cases to the relevant `check_<feature>.py`. Report emulator results and physical device observations separately.

## Commits and Pull Requests

Use short, imperative English subjects such as `fix: prevent a white screen on SD video exit`. Use `feat:` for new behavior. Explain the change and verification in the body.

In pull requests, identify affected firmware images, link related issues when available, and list checks run. Include updated previews for visible changes and rebuild affected UF2 files when shipping firmware. Keep the Chinese README in sync with controls and installation steps.
