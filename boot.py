# Hold B during startup to skip the game and enter the REPL.
import pyb

if pyb.Pin('BTNB', pyb.Pin.IN, pyb.Pin.PULL_UP).value():
    execfile('/sd/main.py')
