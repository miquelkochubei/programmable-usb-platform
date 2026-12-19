# REV0 USB diagnostic

This is a single CDC-ACM device for checking the STM32 before enabling U2
or U3. It reports the application version and the same three words visible
in `g_boot` over SWD. No board has been enumerated yet.

## Build and inspect

Use the [minimal toolchain](minimal.md#build-and-test) on Linux with the Arm
C library (Newlib) installed. The [USB dependencies](../third_party/README.md)
are in the repository. No CubeMX generation or network access is needed.

```bash
./tools/check.sh host
./tools/check.sh usb-diag
/usr/bin/python3 tests/arm/check_image.py build/usb-diag --image usb-diag --emulate
arm-none-eabi-nm -n build/usb-diag/usb-diag.elf | grep -E 'g_boot|usb_run|OTG_HS_IRQHandler'
```

Only the emulation command needs Unicorn. The other outputs are
`build/usb-diag/usb-diag.bin` and `build/usb-diag/usb-diag.map`. A single
`./tools/check.sh` runs the host tests and checks all seven images.

The default `0xCAFE/0x4001` follows the
[TinyUSB example convention](https://github.com/hathach/tinyusb/blob/0.21.0/examples/device/cdc_dual_ports/src/usb_descriptors.c).
It is a temporary choice for isolated lab use. No project allocation has
been confirmed. Set both `USB_VID` and `USB_PID` to four-digit `0x` values
in the environment before building or packaging with an assigned pair.
Use a separate `BUILD_ROOT` to keep two builds. There is no USB serial
number. Identify the unit by the labeled board and the physical host port.

## Startup and SWD diagnosis

The [reset path](minimal.md#from-reset-to-the-debugger) is shared. Both
`usb-diag` and [`io-diag`](io-diag.md) use SysTick. Only `usb-diag` enables
OTG_HS (IRQ 73, vector slot 89) and reserves 8 KiB for the stack.
After the memory and MSIS checks pass, the [board code](../firmware/stm32/bsp/usb_board.c) sets up the internal HS
PHY. It leaves PA2, PA3, U2 boot, UART, SDIO, U3 and LED pins alone.

| Stage | What to inspect if the report stops here |
|---|---|
| 1–2 | [RAM and reset clock](minimal.md#read-the-boot-report) |
| 5 | VOS range 1 and regulator ready bits |
| 6 | Y1 16 MHz crystal, HSE enable and ready bits |
| 7 | Flash latency readback at four wait states |
| 8 | PLL1 initially off, then lock and boost ready. HSE / 1 × 20 / 2 targets 160 MHz on PLL1R. |
| 9 | Actual SYSCLK source in RCC_CFGR1.SWS |
| 10 | PA11 D−, PA12 D+, USB supply and boost, 16 MHz HSE selection for the PHY |
| 11 | Device stack and DWC2 initialization |
| 3 | Boot checks passed. In the USB task, initialization also returned successfully. Host configuration and DTR remain separate observations. |

Each register wait has a one-million-read limit. Error 5 indicates timeout.
During stage 11 a running SysTick can also trap a stalled controller reset
after 1,000 ticks. Error 6 means SysTick setup or stack initialization
returned a failure. A fault stores the [exception number](minimal.md#read-the-boot-report).
If no tty appears, halt the CPU and save the PC, `p/x g_boot` and the
relevant registers before resetting. SysTick cannot detect a masked interrupt
or a stopped clock. No watchdog covers later stack operation.

Compare the [REV0 clock initialization](../firmware/stm32/bsp/usb_board.c) with
[TinyUSB's U5A5 clock setup](https://github.com/hathach/tinyusb/blob/0.21.0/hw/bsp/stm32u5/boards/stm32u5a5nucleo/board.h),
[ST power sequence](https://github.com/STMicroelectronics/stm32u5xx-hal-driver/blob/main/Src/stm32u5xx_hal_pwr_ex.c)
and [PHY reference selection](https://github.com/STMicroelectronics/stm32u5xx-hal-driver/blob/main/Inc/stm32u5xx_hal.h).
The [U5 driver](https://github.com/hathach/tinyusb/blob/0.21.0/src/portable/synopsys/dwc2/dwc2_stm32.h)
uses root port 0. REV0 is bus powered, with no separate ID or VBUS sense
input in the IOC. The device uses software VBUS validity. Confirm the
power path before connection and measure attach, configured and suspend
current on the bench. Low-power suspend behavior remains unverified.

## Descriptors and protocol

The [descriptors](../firmware/stm32/usb/descriptors.c) advertise USB 2.0,
one bus-powered configuration and an IAD grouping CDC control interface 0
and data interface 1. EP0 uses 64 bytes. Interrupt IN `0x81` uses 8 bytes.
Bulk OUT `0x02` and IN `0x82` use 64 bytes at full speed or 512 at high
speed. The qualifier and other-speed configuration describe the alternative.
The 100 mA declaration is provisional. Set the bench limit independently.

After verifying the USB parent, use the [Linux reader](../tools/usb_status.py)
with the expected version for the selected image.

```bash
python3 tools/usb_status.py /dev/ttyACM0 --expect "$(cat firmware/stm32/usb/version.txt)"
```

The reader opens one explicit tty in raw mode, asserts DTR and flushes
old input. It sends LF to end an incomplete request, then `STATUS `,
eight uppercase hexadecimal digits and LF. A fresh token correlates the
reply to this query. It provides no authentication. The device ignores
invalid lines, accepts fragmented requests and pauses when TX space is low.
Use one outstanding query at a time. This is an example from the native test.

```text
STATUS 87654321
REV0 usb-diag 0.1.0-dev4 87654321 00000003 00000000 0C000000
```

The last three fields are the stage, error and masked RCC_CSR reset flags
in hexadecimal. The line ends in LF. The default deadline is two seconds.
The CLI prints one JSON object per query. Use the JSON result when recording
evidence. Command-line usage errors also return 2 without a report.

| Exit | JSON result | Interpretation |
|---|---|---|
| 0 | ok | Current token, expected version if supplied, stage 3 and error 0 |
| 2 | absent | No bytes by the deadline |
| 3 | truncated | Some bytes but no LF by the deadline |
| 4 | invalid | Malformed, overlong or invalid reset bits |
| 5 | stale | Reply token differs |
| 6 | version_mismatch | Version differs from `--expect` |
| 7 | boot_error | Unexpected stage or nonzero error |
| 8 | io_error | Open, tty configuration, transport or disconnect failure |
| 9 | profile_mismatch | The selected tty answered as a different firmware profile |

## What the software tests establish

- The [native test](../tests/host/test_usb.c) drives TinyUSB with a simulated controller. It requests descriptors over EP0 at both speeds, sets configuration and DTR and exchanges bulk data with the [firmware parser](../firmware/stm32/usb/usb_diag.c).
- `usb.malformed` sends 400 seeded malformed streams with varied bytes, lengths and packet boundaries at both speeds. Each stream must be followed by one correct STATUS reply. This checks parser recovery; it does not replace a physical host test.
- The [reader tests](../tests/host/test_reader.py) use Linux pseudo-terminals and responses from that native stack. They also inject corrupt and missing data.
- [Cortex-M33 emulation](../tests/arm/emulate_usb.py) runs the real binary to the first USB task call or a failed startup. Register responses are synthetic. Clock frequency, DWC2 interrupts, signal quality and actual host binding require [bench checks](bench.md).

See [phase 04 evidence](../evidence/04/usb-diag.txt) for the tested builds.
