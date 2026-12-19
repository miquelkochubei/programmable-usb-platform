# REV0 firmware architecture

The first design decision is to keep the STM32 diagnostic path usable with
both optional chips absent. Boot uses internal flash and SRAM. The STM32
owns USB, local input, configuration and recovery. The ESP32-C6 is a
separately booted coprocessor. The host records observations and the
operator decides whether a board passes.

## Executable boundaries today

The build selects **one image at link time**. Reset copies `.data`, clears
`.bss` and calls [main](../firmware/stm32/bsp/main.c). A failed
[boot check](../firmware/stm32/app/boot.c) prevents peripheral startup.
Runtime selection between profiles is future work.

| Image | Clock and interrupts | Responsibility and observation |
|---|---|---|
| [`minimal`](minimal.md) | Reset MSIS, no peripheral interrupts | Check startup, capture reset flags and park. Read `g_boot` over SWD. |
| [`io-diag`](io-diag.md) | Nominal 4 MHz MSIS, SysTick and TIM1 update | Exercise two GPIO outputs and one sampled input. Read `g_io` and `g_boot` over SWD. |
| [`nor-diag`](nor-diag.md) | Nominal 4 MHz MSIS, no interrupts | Read JEDEC ID and 16 bytes through OCTOSPI1. Read `g_nor` and `g_boot` over SWD. |
| [`usb-diag`](usb-diag.md) | HSE, PLL1R, internal HS PHY, SysTick and OTG_HS | Service one CDC-ACM interface. The [reader](../tools/usb_status.py) requests the version and boot report. |
| [`hid-lab`](hid-lab.md) | Same USB clock and interrupts; local button and LED | Send one locally triggered F13 press and release. |
| [`composite-lab`](security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device) | Same USB clock and interrupts; local button and LED | Serve CDC diagnostics and the HID lab controller concurrently. |
| [`msc-lab`](msc-lab.md) | Same USB clock and interrupts; no external storage | Serve a synthetic read-only FAT12 volume for removable-media policy tests. |

The interrupt-driven images each own their vector slots and their own
timebase. [Image checks](../tests/arm/check_image.py) verify the vector
targets, memory layout and which functions survived linking. The
[original diagnostic binaries](../evidence/05/bench.txt) are reference
points for regression checks.

## First implementation of the application boundary

```mermaid
flowchart LR
    S["SysTick IRQ"] -->|milliseconds| B["Board foreground loop"]
    T["TIM1 update IRQ"] -->|update count| B
    G["GPIO input"] -->|active low| B
    B -->|"time, updates, down"| A["io_step in app"]
    H["Host trace"] -->|"same inputs"| A
    A --> R["g_io report and event history"]
    R -->|LED mask| B
    B -->|atomic pin writes| D["LEDs"]
    R --> V["SWD or test assertions"]
```

The [board code](../firmware/stm32/bsp/io_board.c) owns clocks, pin
polarity, safety checks and interrupt acknowledgement. Each ISR increments
one aligned counter. The foreground reads those counters and the switch,
calls [the application](../firmware/stm32/app/io_diag.c) once and applies
changed outputs. A tick between reads can move a sample by one step.
The application requires no CMSIS, global clock or heap. The
[host tests](../tests/host/test_io.c) pass synthetic values directly.

One example explains the boundary. A bouncing switch settles at tick 480.
At tick 500 its 20 ms filter expires just as the timer reaches update 50.
One call records a press and requests both LEDs. The board performs two
pin writes. The [ARM test](../tests/arm/emulate_io.py) checks both writes
in the same iteration and also checks shutdown if the pin guard is lost.

## Scheduling decision

Keep the initial diagnostics cooperative. The I/O loop has fixed work per
wake, and neither timer waits for another service. A worker blocked in a
flash erase or waiting for an ESP reply would break this design.

| Quantity | Estimate or design rule |
|---|---|
| I/O sampling | 1 ms nominal, or 4,000 core cycles at 4 MHz. Gaps above 2 ms restart qualification. |
| Button decision | Given uninterrupted sampling at intervals up to 2 ms, allow up to 2 ms for the first sample, 20 ms stability and up to 2 ms for the final sample, plus execution time. |
| Observed software work | The [test traces](../evidence/07/io-diag.txt) peaked at 141 emulated instructions per synthetic step, including the handler bodies. A sensitivity calculation at 8 cycles per instruction gives 1,128 cycles or 282 µs. The multiplier is an assumption. |
| Unmeasured costs | Real exception entry and return, wake latency, bus waits, jitter, stack high-water marks and peripheral load require board measurements. The estimate is not a worst-case execution guarantee. |

In the USB image, [`usb_run`](../firmware/stm32/bsp/usb_board.c) owns the
loop. TinyUSB currently permits [16 events per task call](../third_party/tinyusb/src/tusb_option.h).
Before combining services, split initialization from polling, give the CDC
parser a per-pass byte budget and measure the longest gap between service
calls under load. Give the combined image a single SysTick owner. Recompute
timer divisors for the active clock tree.

Revisit an RTOS at integration if required drivers block or measured
latency exceeds the agreed service budgets after work has been split into
bounded steps. Record missed deadlines, maximum USB service gap, stack
use and queue overflows before choosing task priorities or adding stacks.

## Integrated system design

The following components are planned. Their [implementation order](roadmap.md)
keeps a software test and a physical acceptance test for each boundary.

| Owner | Contract | Failure behavior |
|---|---|---|
| STM32 board layer | Initialize selected peripherals, read normalized inputs, submit transfers and signal completion. Own all device registers. | Leave affected outputs inactive on setup failure. Retain a readable failure code. |
| Application loop | Consume local inputs, run bounded service steps and apply outputs. Own profile selection and stop decisions. | Boot and reconnect idle. A local stop cancels pending application work. |
| HID lab controller | Require a local two-second arm and a separate short trigger before emitting one F13 press/release pair. | Disconnect or a sampling gap cancels unsent work. A sent key-down keeps release pending until the transport accepts it. |
| USB transport | Parse bounded requests, expose versioned status and apply backpressure. A request token correlates replies only. | Reject invalid frames and clear incomplete state on disconnect. No automatic profile activation. |
| Storage service | Identify the part before use. Validate region, offset and length. Advance one operation through submit, busy poll, verify and completion. | Unknown identity disables writes. Timeout or interrupted update preserves the last valid configuration or defaults. |
| ESP link | Keep power off until requested. Sequence supply, reset, boot and UART handshake. Check version, length and sequence before accepting a response. | Expire outstanding transactions on timeout or peer reset. Disable the affected service and keep local diagnostics available. |
| ESP32-C6 firmware | Start with health and version requests. Keep UART recovery independent of future four-bit SDIO and radio operation. | A restart begins a new session. Discard late replies from the previous one. |
| Host tools | Record image identity, expected behavior, transport observations, errors and run outcomes. | Preserve partial evidence and failed trials. Distinguish simulated results, warm resets and physical cold connects. |

For future asynchronous I/O, the submitting service owns a fixed-size
buffer until completion or confirmed cancellation. A busy service returns
a busy result. Each transaction has an explicit timeout and a bounded
retry policy. USB handling and local stop processing continue while work
is pending. Keep flash writes and radio operations out of interrupt context.

## Failure and recovery boundaries

- Preserve the three-word `g_boot` layout. Stages describe startup. Optional
  service failures have separate health records, following the `g_io`
  example. Reserve the high error bit in `g_boot` for exception reporting.
- A halted CPU or two stopped interrupt streams cannot diagnose themselves
  through the cooperative loop. Use SWD to capture the PC and reports
  before resetting. A future watchdog must check foreground progress,
  preserve the failure cause and avoid a reset loop with an absent module.
- Keep boot recovery independent of the application and optional devices.
  Confirm actual boot options and ROM recovery in phase 06. Keep profile
  selection, wireless management and firmware updates disabled in these
  diagnostic images.

No diagnostic image enables an automatic watchdog reset. `g_boot` lives in
ordinary SRAM and would be cleared at startup; a reset before an operator
captures it can erase the useful fault reason. Before adding a watchdog,
choose and validate a retained record with version, sequence, stage, cause
and CRC. Read it at next boot, expose it over diagnostics and limit repeated
automatic resets. Validate retention over the actual reset and power paths
on the board. A watchdog may then act on measured foreground stalls, while
an unavailable NOR or ESP must leave core diagnostics usable.

The [NOR model](storage.md) gates writes on identity and an explicit
region decision. The read-only [board probe](nor-diag.md) has a bounded
OCTOSPI1 command path. The [ESP link](esp-link.md) has a bounded UART frame
and power sequence model. Physical signals and a combined service schedule
remain the next implementation boundaries.
