# STM32 I/O diagnostic

`io-diag` exercises the button and both LEDs on the reset clock. It drives
GPIO and exposes a report over SWD. It leaves HSE, PLL, USB, external flash
and the ESP32-C6 alone. The [software rehearsal](../evidence/07/io-diag.txt)
is complete. Physical phase 07 remains open.

## Reproduce without a board

Use the [Linux build tools](minimal.md#build-and-test). Unicorn is optional
for the final command. No command here connects to a probe.

```bash
./tools/check.sh host
./tools/check.sh io-diag
python3 tests/arm/check_image.py build/io-diag --image io-diag --emulate
```

The [native tests](../tests/host/test_io.c) exercise the switch filter and
timeouts with explicit inputs. The [Cortex-M33 test](../tests/arm/emulate_io.py)
runs the linked binary and calls its handlers through the vector table
against synthetic registers. It can check register writes and state changes.
Actual interrupt delivery, time, voltage levels and light output require a board.

## How the diagnostic works

After the shared [reset checks](minimal.md#read-the-boot-report), the
[board layer](../firmware/stm32/bsp/io_board.c) checks MSIS range 4 and
undivided AHB and APB2 clocks. The nominal frequency is 4 MHz. See the
[ST clock calculation](https://github.com/STMicroelectronics/cmsis-device-u5/blob/624374fa1e21ca195d6f2102ac0caaa50d0ea4c8/Source/Templates/system_stm32u5xx.c).
The image uses GPIO output mode for both LEDs. TIM1 only generates updates.

| Signal | Configuration | Expected result |
|---|---|---|
| D1 on PA8 | Push-pull, preloaded low | High for the duration of an accepted press |
| D2 on PB14 | Push-pull, preloaded low | Toggle every 50 TIM1 updates, nominally 500 ms per half-period |
| SW1 on PB15 | Input with pull-up, sampled active low | Stable release arms the button, then each stable press increments the count once |
| SysTick | Core clock, LOAD 3999, priority 0, slot 15 | Millisecond counter |
| TIM1 update | PSC 39, ARR 999, priority 1, IRQ 42, slot 58 | One update per 40,000 input clocks, nominally 10 ms |

**Why check PB14 and PB15 together?** A high PB14 can enable a pull-down
on PB15 through the UCPD dead-battery function
([ST DS13543, page 160, note 4](https://www.st.com/resource/en/datasheet/stm32u5a5rj.pdf#page=160)).
Firmware sets and reads back `PWR_UCPDR.UCPD_DBDIS` before writing either
GPIO port and checks the bit again on each wake. The electrical check is
to hold SW1 released through several D2 transitions and measure PB15.

The [application](../firmware/stm32/app/io_diag.c) waits for a stable
release even if SW1 was held at reset. Each transition requires 20 elapsed
ticks of consistent samples. Two samples with the same tick cannot advance
the filter. A gap above two ticks restarts qualification. The filter uses
unsigned differences across counter wrap. See the [scheduling assumptions](firmware-architecture.md#scheduling-decision).

## Read the report

Use the ELF that matches the programmed BIN. Halt between foreground steps
after letting the firmware run freely. Inspect these expressions in GDB.

```gdb
p/x g_boot
p g_io
p g_io.history
```

First check `g_boot.stage == 3` and `g_boot.error == 0`. These describe
startup only. Then check `g_io.error` and that `ms` and `updates` advance
between observations. A zeroed report alone cannot show that I/O started.

The separate [128-byte report](../firmware/stm32/app/io_diag.h) contains
eight 32-bit words and eight history entries. `ms` and `updates` are the
last processed samples. `presses` counts accepted presses. Bits 0 and 1
of `leds` request D1 and D2 respectively. `next` is the next write slot.
Read `retained` entries starting at `(next + 8 - retained) % 8`, wrapping
modulo eight. `overwritten` saturates at `UINT32_MAX`.

| History kind | Meaning of the entry at tick `ms` | `value` |
|---|---|---|
| 1 | Start | Initial SW1 state, 1 for down |
| 2 | Armed | 0 |
| 3 / 4 | Press / release | Cumulative press count |
| 5 | Fault | First I/O error code |

| `g_io.error` | Interpretation |
|---|---|
| 0 | No reported I/O failure |
| 1 | Unexpected MSIS range or bus divider |
| 2 | UCPD protection bit failed readback or was lost |
| 3 | SysTick setup rejected the requested reload |
| 4 | No progress on TIM1 for 30 SysTicks |
| 5 | No progress on SysTick for three TIM1 updates |

An early clock or guard failure leaves GPIO untouched. A detected runtime
failure clears both LED outputs, stops the two timers and returns to
`Idle_Loop`. Exceptions use the shared `g_boot` fault path. If both interrupt
streams stop, the waiting core cannot set a timeout. Capture the PC, both
reports and interrupt state over SWD before reset.

## Phase 07 on REV0

Complete the [bench checks](bench.md) and run `minimal` first. Use the
[run sheet](../tests/hil/run-template.md) and record the actual build hash.

1. Start `io-diag` with SW1 released. Check the initial low levels and D2
   half-period with an instrument. Check PB15 and the press count across
   both D2 levels. Expect high and zero respectively.
2. Press, hold through a D2 transition and release. Check PB15 low while
   held, D1 following the filtered state, and one press and release pair.
   Repeat at the other D2 level. Compare switch bounce with the recorded events.
3. Reset with SW1 down. Keep D1 low and the count at zero until a stable
   release and a new press. Check the second run separately.
4. Save observations, including any mismatch or debugger interference.
   Measure timing while running freely. Verify HSE and PLL separately before
   proceeding to the [USB diagnostic](usb-diag.md).
