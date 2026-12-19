"""Check a linked REV0 image. --emulate also executes reset with synthetic inputs."""

import argparse
from pathlib import Path
import struct
import subprocess


FLASH = 0x08000000
SRAM1 = 0x20000000
SRAM1_END = 0x200C0000
RCC_CR = 0x46020C00
RCC_CFGR1 = 0x46020C1C
RCC_CSR = 0x46020CF4
REPORT = struct.Struct("<III")


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def check_layout(directory, image, name):
    usb = name in ("usb-diag", "hid-lab", "composite-lab", "msc-lab")
    hid = name in ("hid-lab", "composite-lab")
    cdc = name in ("usb-diag", "composite-lab")
    msc = name == "msc-lab"
    io = name == "io-diag"
    nor = name == "nor-diag"
    elf = directory / f"{name}.elf"
    require((directory / f"{name}.map").stat().st_size > 0, "empty link map")
    with elf.open("rb") as f:
        ident, kind, machine, _, entry = struct.unpack("<16sHHII", f.read(28))
    require(ident[:6] == b"\x7fELF\x01\x01" and (kind, machine) == (2, 40),
            "expected a little-endian ELF32 ARM executable")
    nm = subprocess.check_output(["arm-none-eabi-nm", "-S", "--defined-only", elf], text=True)
    symbols = [line.split() for line in nm.splitlines()]
    sym = {fields[-1]: int(fields[0], 16) for fields in symbols}
    sizes = {fields[-1]: int(fields[1], 16) for fields in symbols if len(fields) == 4}

    require(1024 < len(image) <= 4096 * 1024, "unexpected image length")
    sp, reset, *handlers = struct.unpack_from("<256I", image)
    require(sp == sym["_estack"] == SRAM1_END, "invalid initial stack pointer")
    require(sym["_sstack"] == sp - (8192 if usb else 1024), "incorrect stack reservation")
    require(reset == entry == (sym["Reset_Handler"] | 1),
            "ELF entry and Thumb reset vector must both point to Reset_Handler")
    require(FLASH + 1024 <= reset < sym["_sidata"], "reset handler outside Flash code")
    overrides = {15: "SysTick_Handler", 16 + 73: "OTG_HS_IRQHandler"} if usb else {}
    if io:
        overrides = {15: "SysTick_Handler", 16 + 42: "TIM1_UP_IRQHandler"}
    for slot, handler in enumerate(handlers, 2):
        expected = 0 if slot in (8, 9, 10, 13) else sym[overrides.get(slot, "Default_Handler")] | 1
        require(handler == expected, f"unexpected value in vector {slot}")

    data, data_end = sym["_sdata"], sym["_edata"]
    bss, bss_end = sym["_sbss"], sym["_ebss"]
    require(SRAM1 <= data < data_end <= bss < bss_end <= sym["_sstack"],
            "invalid SRAM1 section order or stack overlap")
    require(all(addr % 4 == 0 for addr in (data, data_end, bss, bss_end, sym["_sidata"])),
            "startup loops require word-aligned sections")
    require(sym["_sidata"] + data_end - data == FLASH + len(image),
            "Flash image does not end with the .data initializer")
    require(data <= sym["data_marker"] <= data_end - 4, "marker outside .data")
    require(sizes.get("g_boot") == REPORT.size, "unexpected SWD report size")
    require(bss <= sym["g_boot"] <= bss_end - REPORT.size, "g_boot outside .bss")
    require("boot_probe_component" not in sym, "unexpected optional component probe")
    for symbol in ("g_io", "io_run", "io_step", "TIM1_UP_IRQHandler"):
        require((symbol in sym) == io, f"unexpected linkage for {symbol}")
    if io:
        require(sizes.get("g_io") == 128 and bss <= sym["g_io"] <= bss_end - 128,
                "unexpected I/O report layout")
    for symbol in ("g_nor", "nor_run", "nor_ospi_init"):
        require((symbol in sym) == nor, f"unexpected linkage for {symbol}")
    if nor:
        require(sizes.get("g_nor") == 28 and bss <= sym["g_nor"] <= bss_end - 28,
                "unexpected NOR report layout")
    for func in ("usb_run", "dcd_init", "dwc2_core_init",
                 "tud_descriptor_configuration_cb", "tud_descriptor_other_speed_configuration_cb"):
        require((func in sym) == usb, f"unexpected linkage for {func}")
    for func in ("cdcd_open", "usb_diag_poll"):
        require((func in sym) == cdc, f"unexpected linkage for {func}")
    for func in ("hidd_open", "hid_lab_usb_poll", "hid_board_init", "g_hid_usb"):
        require((func in sym) == hid, f"unexpected linkage for {func}")
    for func in ("mscd_open", "tud_msc_read10_cb", "tud_msc_is_writable_cb"):
        require((func in sym) == msc, f"unexpected linkage for {func}")
    if hid:
        require(sizes.get("g_hid_usb") == 20 and
                bss <= sym["g_hid_usb"] <= bss_end - 20,
                "unexpected HID report layout")
    if cdc:
        version = (Path(__file__).resolve().parents[2] / "firmware/stm32/usb/version.txt").read_bytes()
        label = b"REV0 comp-lab " if hid else b"REV0 usb-diag "
        require(label + version.strip() + b" " in image, "wrong version in flash")
    print(f"{name}: {len(image)} bytes, MSP={sp:#010x}, reset={reset:#010x}, "
          f"g_boot={sym['g_boot']:#010x}")
    return sym


def emulate(image, sym, name, csr, ready, expected, *, cfgr1=0, corrupt=None):
    # The RCC values are inputs. Each entry in ready supplies one MSISRDY sample.
    import unicorn as uc
    from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M33, UC_ARM_REG_SP, UC_ARM_REG_PC,
                                   UC_ARM_REG_IPSR)

    cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M33)
    cpu.mem_map(FLASH, (len(image) + 4095) & ~4095, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
    cpu.mem_write(FLASH, image)
    cpu.mem_map(SRAM1, SRAM1_END - SRAM1, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
    cpu.mem_write(SRAM1, b"\xA5" * (SRAM1_END - SRAM1))
    cpu.mem_map(0x46020000, 4096, uc.UC_PROT_READ)
    cpu.mem_write(RCC_CSR, struct.pack("<I", csr))
    cpu.mem_write(RCC_CFGR1, struct.pack("<I", cfgr1))
    reads = []
    samples = iter(ready)

    def record_read(_cpu, _access, address, size, _value, _user_data):
        reads.append((address, size))
        if address == RCC_CR:
            cr = 0x35 if next(samples, "0") == "1" else 0x31
            cpu.mem_write(RCC_CR, struct.pack("<I", cr))

    cpu.hook_add(uc.UC_HOOK_MEM_READ, record_read, begin=0x46020000, end=0x46020FFF)

    # Supply the two words a Cortex-M fetches in hardware on reset.
    sp, reset = struct.unpack_from("<II", image)
    cpu.reg_write(UC_ARM_REG_SP, sp)
    cpu.emu_start(reset, sym["main"], count=10000)
    require(cpu.reg_read(UC_ARM_REG_PC) == sym["main"], "reset did not reach main")
    data = cpu.mem_read(sym["_sdata"], sym["_edata"] - sym["_sdata"])
    bss = cpu.mem_read(sym["_sbss"], sym["_ebss"] - sym["_sbss"])
    require(data == image[sym["_sidata"] - FLASH:], ".data was not copied")
    require(not any(bss), ".bss was not zeroed")
    if corrupt == "data":
        cpu.mem_write(sym["data_marker"], bytes(4))
    elif corrupt == "bss":
        cpu.mem_write(sym["g_boot"] + 8, b"\xA5" * 4)

    cpu.emu_start(sym["main"] | 1, sym["Idle_Loop"], count=10000)
    require(cpu.reg_read(UC_ARM_REG_PC) == sym["Idle_Loop"], "main did not return")
    require(cpu.reg_read(UC_ARM_REG_SP) == sp, "stack imbalance on return")
    expected_reads = [(RCC_CSR, 4)] + [(RCC_CR, 4), (RCC_CFGR1, 4)] * len(ready)
    require(reads == expected_reads, f"{name}: unexpected RCC reads: {reads}")
    result = REPORT.unpack(cpu.mem_read(sym["g_boot"], REPORT.size))
    require(result == expected, f"{name}: g_boot={result}, expected {expected}")
    stage, error, flags = result
    print(f"{name}: CSR={csr:#010x}, polls={len(ready)}, g_boot=({stage}, {error}, {flags:#010x})")

    if name == "normal":
        # Enter the handler directly. This checks its code, not hardware stacking.
        for ipsr in (3, 16):
            vector, = struct.unpack_from("<I", image, 4 * ipsr)
            cpu.reg_write(UC_ARM_REG_IPSR, ipsr)
            cpu.emu_start(vector, sym["Fault_Loop"], count=16)
            require(cpu.reg_read(UC_ARM_REG_PC) == sym["Fault_Loop"], "unexpected fault exit")
            require(cpu.reg_read(UC_ARM_REG_SP) == sp, "fault handler changed SP")
            fault = REPORT.unpack(cpu.mem_read(sym["g_boot"], REPORT.size))
            require(fault == (stage, 0x80000000 | ipsr, flags), f"bad exception report {fault}")
            print(f"handler: IPSR={ipsr}, g_boot=({stage}, {fault[1]:#010x}, {flags:#010x})")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--image", choices=("minimal", "io-diag", "nor-diag", "usb-diag", "hid-lab", "composite-lab", "msc-lab"), default="minimal")
    parser.add_argument("--emulate", action="store_true")
    args = parser.parse_args()
    binary = (args.directory / f"{args.image}.bin").read_bytes()
    symbols = check_layout(args.directory, binary, args.image)
    if args.emulate and args.image in ("usb-diag", "hid-lab", "composite-lab", "msc-lab"):
        from emulate_usb import exercise
        exercise(binary, symbols, hid=args.image in ("hid-lab", "composite-lab"))
    elif args.emulate and args.image == "io-diag":
        from emulate_io import exercise
        exercise(binary, symbols)
    elif args.emulate and args.image == "nor-diag":
        from emulate_nor import exercise
        exercise(binary, symbols)
    elif args.emulate:
        emulate(binary, symbols, "normal", 0x0C006600, "11", (3, 0, 0x0C000000))
        emulate(binary, symbols, "no_flags", 0x01FFFFFF, "11", (3, 0, 0), cfgr1=0x03)
        emulate(binary, symbols, "wrong_source", 0x10000000, "1", (2, 3, 0x10000000), cfgr1=0x08)
        emulate(binary, symbols, "unready", 0x20000000, "00000000", (2, 4, 0x20000000))
        emulate(binary, symbols, "unstable", 0x40000000, "10101010", (2, 4, 0x40000000))
        emulate(binary, symbols, "last_pair", 0x82000000, "00000011", (3, 0, 0x82000000))
        emulate(binary, symbols, "bad_data", 0xFFFFFFFF, "", (1, 1, 0xFE000000), corrupt="data")
        emulate(binary, symbols, "dirty_bss", 0x04000000, "", (1, 2, 0x04000000), corrupt="bss")
