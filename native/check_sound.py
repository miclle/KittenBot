"""Record each hardware PWM start in the existing ARM game simulations."""
import struct
from unicorn import UC_HOOK_MEM_WRITE


def watch_pwm(cpu):
    periods = []

    def timer(machine, access, addr, size, value, user):
        if not value & 1:
            return
        def reg(address):
            return struct.unpack('<I', machine.mem_read(address, 4))[0]
        assert reg(0x40023840) & 4 and reg(0x40000828) == 15
        assert reg(0x40020424) & 15 == 2 and (reg(0x40020400) >> 16) & 3 == 2
        assert reg(0x40000820) == 256 and reg(0x4000081c) == 0x68
        period = reg(0x4000082c) + 1
        assert 0 < reg(0x4000083c) <= period * 12 // 100
        periods.append(period)

    cpu.hook_add(UC_HOOK_MEM_WRITE, timer, begin=0x40000800, end=0x40000800)
    return periods


def check_pwm(periods, expected_hz):
    expected = [1000000 // hz for hz in expected_hz]
    assert periods == expected, (periods, expected)
    print('PWM start frequencies verified:', expected_hz)
