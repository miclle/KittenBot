"""Quick Paw. Meowbit STM32, playable with just the LEDs and either A or B."""
import pyb
from time import ticks_ms, ticks_diff, sleep_ms

green = pyb.LED(1)
red = pyb.LED(2)
a = pyb.Pin('BTNA', pyb.Pin.IN, pyb.Pin.PULL_UP)
b = pyb.Pin('BTNB', pyb.Pin.IN, pyb.Pin.PULL_UP)
up = pyb.Pin('UP', pyb.Pin.IN, pyb.Pin.PULL_UP)
tone = pyb.Timer(4, freq=1500)
speaker = tone.channel(3, pyb.Timer.PWM, pin=pyb.Pin('BUZZ'), pulse_width_percent=0)
lcd = None
# The backlight is independent of the LCD controller.
backlight = pyb.Pin('PB3', pyb.Pin.OUT_PP)
backlight.low()


def pressed():
    return not a.value() or not b.value()


def beep(hz, duration):
    tone.freq(hz)
    speaker.pulse_width_percent(12)
    try:
        sleep_ms(duration)
    finally:
        speaker.pulse_width_percent(0)


def lights(r, g):
    if r:
        red.on()
    else:
        red.off()
    if g:
        green.on()
    else:
        green.off()


def init_lcd():
    global lcd, fb
    import meowbit
    lcd = meowbit.screen
    fb = meowbit.fb


def card(title, caption, color, streak):
    global lcd
    print('PAW', title, caption, streak)
    if lcd is None:
        return
    try:
        fb.fill(0x0B1028)
        fb.rect(2, 2, 156, 124, color)
        fb.text('QUICK PAW', 44, 10, 0xFFFFFF)
        for i in range(5):
            fb.fill_rect(34 + i*19, 23, 16, 4, 0xFFCC42 if i < streak else 0x384265)
        # Cat ears, face, eyes and whiskers
        for i in range(13):
            fb.hline(53, 33+i, i+1, color)
            fb.hline(106-i, 33+i, i+1, color)
        fb.fill_rect(53, 46, 54, 26, color)
        for x in (64, 91):
            fb.fill_rect(x, 51, 5, 9, 0x0B1028)
            fb.fill_rect(x, 51, 2, 2, 0xFFFFFF)
        for x in (43, 103):
            for y in (62, 67):
                fb.hline(x, y, 14, 0xFFFFFF)
        fb.fill_rect(77, 61, 6, 3, 0x0B1028)
        fb.fill_rect(10, 79, 140, 19, color)
        fb.text(title, 80-len(title)*4, 85, 0)
        fb.text(caption, 80-len(caption)*4, 107, 0xFFFFFF)
        lcd.refresh()
    except Exception as err:
        lcd = None
        print('LCD', err)


def play():
    streak = 0
    tried_lcd = False
    while True:
        card('A OR B', '5 IN A ROW', 0x62CFFF, streak)
        # Both on or both off = waiting for a new round.
        while pressed():
            sleep_ms(8)
        while not pressed():
            if not up.value() and not tried_lcd:
                tried_lcd = True
                try:
                    init_lcd()
                    card('A OR B', '5 IN A ROW', 0x62CFFF, streak)
                except Exception as err:
                    print('LCD init', err)
            on = ticks_ms() // 500 % 2
            lights(on, on)
            sleep_ms(8)
        lights(True, False)
        print('BUTTON', 'A' if not a.value() else 'B')
        beep(700, 75)
        card('WAIT', 'LET GO', 0xFF5360, streak)
        while pressed():
            sleep_ms(5)
        sleep_ms(30)
        delay = 1100 + pyb.micros() % 2600
        start = ticks_ms()
        while not pressed() and ticks_diff(ticks_ms(), start) < delay:
            sleep_ms(2)
        if pressed():
            result = 'TOO EARLY'
        else:
            limit = 2500 - 350*streak
            card('GO!', 'A OR B', 0x35F89A, streak)
            lights(False, True)
            backlight.high()
            start = ticks_ms()
            tone.freq(1200)
            speaker.pulse_width_percent(6)
            while not pressed() and ticks_diff(ticks_ms(), start) < limit:
                sleep_ms(2)
            speaker.pulse_width_percent(0)
            elapsed = ticks_diff(ticks_ms(), start)
            if lcd is None:
                backlight.low()
            result = 'TOO SLOW' if elapsed >= limit else ''
            sleep_ms(120)
        lights(False, False)
        if result:
            streak = 0
            card(result, 'TRY AGAIN', 0xFF5360, streak)
            count = 3
        else:
            streak += 1
            card('YOU WIN!' if streak == 5 else 'NICE!', str(elapsed)+' MS', 0x35F89A, streak)
            count = streak
        for _ in range(count):
            lights(bool(result), not result)
            beep(320 if result else 1600, 80)
            sleep_ms(65)
            lights(False, False)
            sleep_ms(115)
        if streak == 5:
            for i in range(10):
                lights(i%2, 1-i%2)
                sleep_ms(95)
            beep(900, 400)
            streak = 0
        sleep_ms(650)


try:
    play()
finally:
    backlight.low()
    speaker.pulse_width_percent(0)
    lights(False, False)
