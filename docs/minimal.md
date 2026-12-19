# STM32U5A5RJT6 reset diagnostic

The `minimal` image checks memory initialization, captures reset flags and
samples the active clock. It assumes internal flash boot with TrustZone disabled.
Verify the actual device boot options on the bench. This image leaves GPIO,
USB, HSE, PLL, external flash and the ESP untouched.

## Build and test

Run from the repository root on Linux. The [build script](../tools/check.sh)
uses Bash, CMake 3.20+, Ninja, a native C11 compiler, Python 3.9+, sha256sum,
and GNU Arm GCC and Binutils with the `arm-none-eabi-` prefix.

```bash
./tools/check.sh minimal
./tools/check.sh host
```

The host tests link [boot_run](../firmware/stm32/app/boot.c) with a simulated
clock. The Cortex-M33 build links the same code with [read-only RCC access](../firmware/stm32/bsp/clock.c)
and writes `minimal.elf`, `minimal.map` and `minimal.bin` under `build/minimal/`.
The host suite also runs the [USB tests](usb-diag.md) on Linux. The
`minimal` target alone requires no USB dependencies. CubeMX and a physical
board are unnecessary for these tests.

To check reproducibility without overwriting existing builds, compare the raw
binaries from two fresh directories with the same compiler. ELF debug sections
can include build paths. Use the [phase 03 results](../evidence/03/diagnostics.txt)
for the current layout. The [phase 01 build](../evidence/01/build.txt) predates the third report word.

```bash
out=$(mktemp -d)
BUILD_ROOT="$out/a" ./tools/check.sh minimal
BUILD_ROOT="$out/b" ./tools/check.sh minimal
cmp "$out/a/minimal/minimal.bin" "$out/b/minimal/minimal.bin"
```

## From reset to the debugger

1. The [linker script](../firmware/stm32/bsp/stm32u5a5rj.ld) places the vector table at `0x08000000`, uses 4 MiB of flash and 768 KiB of SRAM1, and reserves the top 1 KiB of SRAM1 for the stack. The linker checks separation. Peak stack use remains unmeasured.
2. The first two vector words supply the initial MSP and Thumb reset entry. [Reset_Handler](../firmware/stm32/bsp/startup.S) copies `.data` from flash to SRAM1, clears `.bss` and calls [main](../firmware/stm32/bsp/main.c).
3. The diagnostic samples all three `.bss` words in `g_boot` before writing to them. It saves the reset flags even if the `.data` marker or a cleared word is wrong. A memory error stops the clock checks.
4. Each poll reads `RCC_CR.MSISRDY` and `RCC_CFGR1.SWS`. A source other than MSIS fails immediately. Two consecutive ready samples within eight polls pass. This software limit bounds the loop without a timer. Frequency and oscillator stability still require measurement.

## Read the boot report

With the matching ELF loaded in an attached debugger, halt at `Idle_Loop`
after `main` returns or at `Fault_Loop` after an exception. Capture the
[report](../firmware/stm32/app/boot.h) before resetting the board.

```gdb
p/x g_boot
x/3wx &g_boot
x/wx 0x46020cf4
```

The three words are `stage`, `error` and `reset_flags`. The first two offsets
are unchanged. The report lives in `.bss` and is cleared at each boot.

| Stage | Error | Interpretation |
|---|---|---|
| 3 | 0 | Memory probes passed. MSIS was selected and ready twice in succession. |
| 1 | 1 | Incorrect `.data` marker. |
| 1 | 2 | The report in `.bss` was not cleared. |
| 2 | 3 | The active clock source differs from MSIS. |
| 2 | 4 | No consecutive pair of ready samples within eight polls. |
| 4 | 5 | The optional component did not respond within the poll budget. Host test only. |
| Any | Bit 31 set | Unexpected exception. The low nine bits hold the IPSR exception number. |

The [default handler](../firmware/stm32/bsp/startup.S) writes only the error
word, then parks without further stack use. For example, `0x80000003` indicates
HardFault. If the exception precedes RAM initialization or reset flag capture,
the other fields may be invalid. The handler does not recover the faulting PC.
See the [Cortex-M33 IPSR definition](https://github.com/ARM-software/CMSIS_6/blob/main/CMSIS/Core/Include/core_cm33.h#L338-L351).

### Reset flags

The third word is `RCC_CSR & 0xFE000000` at boot. The non-secure address is
`0x46020C00 + 0xF4`. The diagnostic leaves `RMVF` untouched. Flags may accumulate
across resets. Record every set bit and the debugger reset mode before
attributing a cause. A zero mask means no recorded flags.

| Bit | 31 | 30 | 29 | 28 | 27 | 26 | 25 |
|---|---|---|---|---|---|---|---|
| Flag | LPWRRSTF | WWDGRSTF | IWDGRSTF | SFTRSTF | BORRSTF | PINRSTF | OBLRSTF |
| Source | Low power | Window watchdog | Independent watchdog | Software | Brownout | NRST | Option byte loader |

For example, `0x14000000` has both software and pin flags set. It contains no
ordering information. See [ST's STM32U5A5 register definitions](https://github.com/STMicroelectronics/cmsis-device-u5/blob/main/Include/stm32u5a5xx.h#L17585-L17608)
and [reset flag clearing](https://github.com/STMicroelectronics/stm32u5xx-hal-driver/blob/main/Inc/stm32u5xx_hal_rcc.h#L4238-L4243).

### Optional component probe

The host tests call `boot_probe_component` after the core checks. A non-blocking
callback reports presence on each attempt. Zero budget skips all reads and
reports a timeout. A prior boot failure is preserved. The budget limits calls,
so the callback must itself return promptly. The linker removes this unused
path from `minimal` and the layout test checks that it is absent.

## Inspect the linked image

Inspect the image loaded on the board. Compare `_sidata` with `_sdata`
to see why the load and runtime addresses of `.data` differ. In the recorded
build, the reset vector is `0x08000401`. Bit 0 selects Thumb, so the first
instruction is at `0x08000400`.

```bash
arm-none-eabi-objdump -h build/minimal/minimal.elf
arm-none-eabi-nm -n build/minimal/minimal.elf
od -An -N8 -tx4 build/minimal/minimal.bin
```

## Optional CPU emulation

CTest runs [image layout checks](../tests/arm/check_image.py) with the Python
standard library. For CPU emulation use an interpreter with Unicorn and
Cortex-M33 support. The recorded run used Unicorn 2.1.4.

```bash
/usr/bin/python3 tests/arm/check_image.py build/minimal --emulate
```

The test fills SRAM with `0xA5`, loads the reset vectors and verifies both
memory sections at entry to `main`. It injects RCC values and memory errors,
checks the exact register read sequence, then verifies the stack, report and
return to `Idle_Loop`. It also enters the exception handler directly with
two synthetic IPSR values. [Recorded results](../evidence/03/diagnostics.txt)
cover the handler instructions. Hardware exception entry, electrical reset and
oscillator behavior remain [bench checks](milestones.md).

ST references for comparison include the [device definitions](https://github.com/STMicroelectronics/cmsis-device-u5/blob/main/Include/stm32u5a5xx.h),
[GCC startup](https://github.com/STMicroelectronics/cmsis-device-u5/blob/main/Source/Templates/gcc/startup_stm32u5a5xx.s)
and [system initialization](https://github.com/STMicroelectronics/cmsis-device-u5/blob/main/Source/Templates/system_stm32u5xx.c).
