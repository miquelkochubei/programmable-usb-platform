"""Execute the usb-diag ARM binary with explicit register inputs, up to tud_task()."""

import struct

import unicorn as uc
from unicorn.arm_const import UC_CPU_ARM_CORTEX_M33, UC_ARM_REG_PC, UC_ARM_REG_SP


FLASH, RAM, RCC, PWR = 0x08000000, 0x20000000, 0x46020C00, 0x46020800
ACR, PHY, GPIOA, OTG = 0x40022000, 0x46000474, 0x42020000, 0x42040000
WORD = struct.Struct("<I")


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def run(image, sym, blocked, hid=False):
    cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M33)
    cpu.mem_map(FLASH, (len(image) + 4095) & ~4095, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
    cpu.mem_write(FLASH, image)
    cpu.mem_map(RAM, 0xC0000)
    cpu.mem_write(RAM, b"\xA5" * 0xC0000)
    for base in (ACR, GPIOA, OTG, PHY & ~4095, PWR & ~4095, 0xE000E000):
        cpu.mem_map(base, 4096)

    def read(addr):
        return WORD.unpack(cpu.mem_read(addr, 4))[0]

    def write(addr, value):
        cpu.mem_write(addr, WORD.pack(value))

    # On the next read following a write, inject the chosen hardware response.
    # Remove the read hook so that timeout loops run at emulator speed.
    def respond(addr, response):
        def store(_cpu, _access, _addr, size, value, _data):
            check(size == 4, f"non-word write at {addr:#x}")

            def load(*_args):
                cpu.hook_del(handle)
                write(addr, response(value))

            handle = cpu.hook_add(uc.UC_HOOK_MEM_READ, load, begin=addr, end=addr)

        cpu.hook_add(uc.UC_HOOK_MEM_WRITE, store, begin=addr, end=addr)

    write(RCC, 0x35)
    write(RCC + 0xF4, 0x0C006600)
    write(PWR + 0x3C, 0x38000)  # ACTVOS=range 1, ACTVOSRDY
    write(GPIOA, 0xABFFFFFF)
    write(GPIOA + 0x0C, 0x64000000)
    write(OTG + 0x40, 0 if blocked == 11 else 0x4F54411A)  # synthetic DWC2 ID
    write(OTG + 0x48, 1 << 6)  # internal UTMI PHY
    write(OTG + 0x10, 1 << 31)  # AHB idle

    def power(value):
        if blocked == 5:
            return value
        if blocked != 10 and value & (1 << 20):
            value |= 1 << 13
        return value | 0xC000  # VOSRDY + BOOSTRDY

    def oscillators(value):
        if blocked != 6 and value & (1 << 16):
            value |= 1 << 17
        if blocked != 8 and value & (1 << 24):
            value |= 1 << 25
        return value

    respond(PWR + 0x0C, power)
    respond(RCC, oscillators)
    respond(ACR, lambda value: 0 if blocked == 7 else value)
    respond(RCC + 0x1C, lambda value: value if blocked == 9 else value | ((value & 3) << 2))
    respond(OTG + 0x10, lambda _: 1 << 31)  # acknowledge core reset and FIFO flushes

    sp, entry = struct.unpack_from("<II", image)
    cpu.reg_write(UC_ARM_REG_SP, sp)
    stop = sym["Idle_Loop" if blocked else "tud_task_ext"]
    cpu.emu_start(entry, stop, timeout=3000000, count=12000000)
    pc = cpu.reg_read(UC_ARM_REG_PC)
    result = struct.unpack("<III", cpu.mem_read(sym["g_boot"], 12))
    expected = (blocked or 3, 6 if blocked == 11 else 5 if blocked else 0, 0x0C000000)
    check(pc == stop and result == expected, f"blocked={blocked} PC={pc:#x} g_boot={result}")
    if blocked:
        check(cpu.reg_read(UC_ARM_REG_SP) == sp, "stack imbalance on failure")
        check(not read(OTG + 8), "controller interrupts enabled after failed setup")
    else:
        check(read(ACR) & 15 == 4 and read(RCC + 0x1C) & 15 == 15, "clock selection")
        check(read(RCC + 0x28) == 0x4000F and read(RCC + 0x34) == 0x01010213, "PLL1")
        check(read(sym["SystemCoreClock"]) == 160000000, "core frequency variable")
        check(read(PHY) == 13 and read(PWR + 0x10) & 0x10000000, "16 MHz PHY selection")
        expected_mode = 0xABFFFFFF & ~(5 << 22)
        if hid:
            expected_mode = (expected_mode & ~(3 << 16)) | (1 << 16)
            check(read(GPIOA + 0x18) == (1 << 24), "HID D1 did not start off")
            check(read(0x4202040C) & (3 << 30) == (1 << 30), "HID button pull-up")
            check(read(PWR + 0x2C) & 1, "UCPD dead-battery path not disabled")
        check(read(GPIOA) == expected_mode, "unexpected mode change")
        check(read(GPIOA + 0x0C) == 0x64000000 and read(GPIOA + 0x24) == 0xAA000, "GPIOA")
        check(read(0xE000ED08) == FLASH and read(0xE000E108) == (1 << 9), "VTOR / IRQ73")
        check(read(OTG + 8) & 1 and read(OTG + 12) & (1 << 30), "DWC2 device interrupts")
        check(read(OTG + 0x800) & 3 == 0, "DWC2 not configured for HS")
    print(f"blocked={blocked or 'none'} g_boot={result} stop={stop:#010x}")


def exercise(image, sym, hid=False):
    for stage in (None, 5, 6, 7, 8, 9, 10, 11):
        run(image, sym, stage, hid=hid)
