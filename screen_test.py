"""Meowbit STM32 display test. Leave the test card on screen."""
from meowbit import fb, screen


def draw_card(fb):
    # The Meowbit firmware accepts 0xRRGGBB in its framebuffer methods.
    white = 0xFFFFFF
    gold = 0xFFB43C
    mint = 0x50FFCF
    fb.fill(0x0B1634)
    fb.rect(0, 0, 160, 128, white)
    fb.text("MEOWBIT", 52, 8, mint)
    fb.hline(9, 11, 34, mint)
    fb.hline(117, 11, 34, mint)

    cat = (
        "..O.........O..",
        "..OO.......OO..",
        "..OPO.....OPO..",
        "..OPPOOOOOPPO..",
        ".OOOOOOOOOOOOO.",
        ".OOOOOOOOOOOOO.",
        ".OOO#OOOOO#OOO.",
        "WOOO#OOWOO#OOOW",
        ".OPPWWWPWWWPPO.",
        "WOOWW#WWW#WWOOW",
        "..OOWW###WWOO..",
        "...OOOOOOOOO...",
    )
    palette = {"O": gold, "W": white, "P": 0xFF6088, "#": 0x100820}
    for y, row in enumerate(cat):
        for x, key in enumerate(row):
            if key != ".":
                fb.fill_rect(50 + 4*x, 21 + 4*y, 4, 4, palette[key])
    for x, y in ((24, 36), (37, 55), (135, 49), (122, 30)):
        fb.hline(x - 3, y, 7, gold)
        fb.vline(x, y - 3, 7, gold)

    fb.text("160 x 128", 44, 75, white)
    colors = (0xFF0000, 0x00FF00, 0x0000FF, 0x00FFFF, 0xFF00FF, 0xFFFF00, white)
    for i, color in enumerate(colors):
        fb.fill_rect(10 + 20*i, 90, 20, 17, color)
    for i in range(10):
        fb.fill_rect(10 + 14*i, 110, 14, 10, (255*i // 9) * 0x010101)


draw_card(fb)
screen.refresh()
