"""Exercise the linked io-diag image with synthetic GPIO samples and direct ISR calls."""

import struct

import unicorn as uc
from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M33, UC_ARM_REG_IPSR, UC_ARM_REG_LR,
                               UC_ARM_REG_PC, UC_ARM_REG_SP)


FLASH, RAM, RCC = 0x08000000, 0x20000000, 0x46020C00
UCPDR, PORT_A, PORT_B, TIM1 = 0x4602082C, 0x42020000, 0x42020400, 0x40012C00
SYSTICK, NVIC, VTOR = 0xE000E010, 0xE000E100, 0xE000ED08
WORD = struct.Struct("<I")


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def run(image, sym, case):
    cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M33)
    cpu.mem_map(FLASH, (len(image) + 4095) & ~4095, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
    cpu.mem_write(FLASH, image)
    cpu.mem_map(RAM, 0xC0000)
    cpu.mem_write(RAM, b"\xA5" * 0xC0000)
    for base in (0x46020000, PORT_A, 0x40012000, 0xE000E000):
        cpu.mem_map(base, 4096)

    def read(addr):
        return WORD.unpack(cpu.mem_read(addr, 4))[0]

    def write(addr, value):
        cpu.mem_write(addr, WORD.pack(value))

    def report():
        return struct.unpack("<8I", cpu.mem_read(sym["g_io"], 32))

    # Seed unused fields to expose accidental whole-port writes.
    write(RCC, 0x35)
    write(RCC + 0xF4, 0x0C005000 if case == "wrong_range" else 0x0C004000)
    if case == "prescaler":
        write(RCC + 0x20, 4 << 8)
    if case == "icscr":
        write(RCC + 0x08, (4 << 28) | (1 << 23))
        write(RCC + 0xF4, 0x0C005000)
    write(UCPDR, 2)
    write(PORT_A, 0xABFFFFFF)
    write(PORT_B, 0xFFFFFFFF)
    write(PORT_A + 0x0C, 0x64000000)
    write(PORT_B + 0x0C, 0x00000055)
    write(PORT_B + 0x10, 1 << 15)

    if case == "guard_denied":
        cpu.hook_add(uc.UC_HOOK_MEM_READ, lambda *_: write(UCPDR, 2), begin=UCPDR, end=UCPDR)

    writes = []

    def track(_cpu, _access, addr, size, value, _arg):
        check(size == 4, f"unexpected access width at {addr:#x}")
        writes.append(addr)
        if addr in (PORT_A + 0x18, PORT_B + 0x18):
            pin = 8 if addr == PORT_A + 0x18 else 14
            check(value in (1 << pin, 1 << (pin + 16)), "unexpected BSRR mask")
            check(value != 1 << pin or read(UCPDR) & 1, "LED driven before UCPD guard")

    cpu.hook_add(uc.UC_HOOK_MEM_WRITE, track, begin=0x40000000, end=0x4FFFFFFF)
    sp, reset = struct.unpack_from("<II", image)
    cpu.reg_write(UC_ARM_REG_SP, sp)
    idle = sym["Idle_Loop"]

    def resume(pc):
        cpu.emu_start(pc | 1, idle, count=10000)
        pos = cpu.reg_read(UC_ARM_REG_PC)
        check(pos == idle or cpu.mem_read(pos - 2, 2) == b"\x30\xBF", f"unexpected stop {pos:#x}")
        return pos

    def interrupt(slot):
        # Preserve thread context explicitly. This models handler work only.
        context = cpu.context_save()
        cpu.reg_write(UC_ARM_REG_IPSR, slot)
        cpu.reg_write(UC_ARM_REG_LR, idle | 1)
        cpu.emu_start(read(FLASH + 4 * slot), idle, count=100)
        check(cpu.reg_read(UC_ARM_REG_PC) == idle, "ISR failed to return")
        cpu.context_restore(context)

    # Count instructions per synthetic step, including the direct handlers.
    # This excludes exception-entry overhead and is not a cycle count.
    instructions = 0

    def count(*_args):
        nonlocal instructions
        instructions += 1

    cpu.hook_add(uc.UC_HOOK_CODE, count)
    pc = resume(reset)
    boot = bytes(cpu.mem_read(sym["g_boot"], 12))
    check(boot == struct.pack("<III", 3, 0, 0x0C000000), "unexpected boot report")
    if case in ("wrong_range", "prescaler", "guard_denied"):
        expected = 2 if case == "guard_denied" else 1
        check(pc == idle and report()[0] == expected, f"{case}: startup failure not reported")
        check(not any(PORT_A <= addr < PORT_A + 0x1000 for addr in writes), "early GPIO write")
        check(not read(TIM1) and not read(SYSTICK), "timer started on guard failure")
        print(f"{case}: error={expected}, no GPIO writes")
        return

    check(pc != idle and report()[0] == 0, "startup failed")
    check(read(UCPDR) == 3, "UCPD dead battery path")
    check(read(RCC + 0x8C) == 3 and read(RCC + 0x94) == 4 and read(RCC + 0xA4) == 1 << 11,
          "unexpected peripheral clocks")
    check(read(PORT_A) == 0xABFDFFFF and read(PORT_B) == 0x1FFFFFFF, "GPIO mode")
    check(read(PORT_A + 0x0C) == 0x64000000 and read(PORT_B + 0x0C) == 0x40000055, "pulls")
    for port, pin in ((PORT_A, 8), (PORT_B, 14)):
        check(writes.index(UCPDR) < writes.index(port + 0x18) < writes.index(port), "mode order")
        check(read(port + 0x18) == 1 << (pin + 16), "output not preloaded low")
    check(read(VTOR) == FLASH and read(NVIC + 4) == 1 << 10, "VTOR or IRQ42")
    check(read(SYSTICK + 4) == 3999 and read(SYSTICK) == 7, "SysTick configuration")
    check(read(TIM1 + 0x28) == 39 and read(TIM1 + 0x2C) == 999, "TIM1 divisors")
    check(read(TIM1) == 5 and read(TIM1 + 0x0C) == 1, "TIM1 start")

    interrupt(58)  # spurious delivery with UIF clear
    check(read(sym["timer_updates"]) == 0, "spurious update counted")
    peak = 0
    for t in range(1, 531):
        instructions = 0
        # The second press qualifies on the same step as the heartbeat.
        down = 25 <= t <= 60 or 480 <= t <= 509
        write(PORT_B + 0x10, 0 if down else 1 << 15)
        if case != "missing_timer" and t % 10 == 0:
            write(TIM1 + 0x10, 1)
            interrupt(58)
            check(read(TIM1 + 0x10) == 0, "UIF not acknowledged")
        if case != "missing_tick":
            interrupt(15)
        elif t % 10:
            continue  # Neither interrupt fired. The core remains asleep.
        if case == "guard_lost" and t == 501:
            write(UCPDR, 2)
        pc = resume(pc)
        peak = max(peak, instructions)
        if pc == idle:
            break
        if case in ("icscr", "guard_lost"):
            mask = (1 if 45 <= t < 81 or 500 <= t < 530 else 0) | (2 if t >= 500 else 0)
            check(report()[4] == mask, f"t={t} unexpected LED mask {report()[4]}")
            for port, led, pin in ((PORT_A, 1, 8), (PORT_B, 2, 14)):
                check(read(port + 0x18) == 1 << (pin if mask & led else pin + 16), "LED write")

    check(cpu.mem_read(sym["g_boot"], 12) == boot, "io-diag changed g_boot")
    if case == "icscr":
        check(pc != idle and report()[:5] == (0, 530, 53, 2, 2), "unexpected final state")
    else:
        error, stop = {"missing_timer": (4, 30), "missing_tick": (5, 30), "guard_lost": (2, 501)}[case]
        check(pc == idle and t == stop and report()[0] == error, f"{case}: wrong stop at {t}")
        check(report()[4] == 0 and read(PORT_A + 0x18) == 1 << 24 and
              read(PORT_B + 0x18) == 1 << 30, "LEDs not cleared")
        check(not read(SYSTICK) and not read(TIM1) and not read(TIM1 + 0x0C), "timer left on")
        check(cpu.reg_read(UC_ARM_REG_SP) == sp, "unbalanced stack")
    check(peak > 0, "missing execution trace")
    print(f"{case}: step={t}, error/ms/updates/presses/leds={report()[:5]}, peak_insns={peak}")


def exercise(image, sym):
    for case in ("icscr", "wrong_range", "prescaler", "guard_denied",
                 "guard_lost", "missing_timer", "missing_tick"):
        run(image, sym, case)
