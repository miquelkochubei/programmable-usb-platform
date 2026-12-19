# STM32 NOR read diagnostic

`nor-diag` starts from the reset MSIS clock, configures OCTOSPI1 and the
six connected pins, reads the JEDEC ID and then reads 16 bytes at address
zero. It stops at `Idle_Loop`. The image has no program or erase path and
does not enable the storage core's write authorization. The [NOR core and
record format](storage.md) are tested separately.

## Build and inspect

```bash
./tools/check.sh nor-diag
python3 -B tests/arm/check_image.py build/nor-diag --image nor-diag --emulate
```

The ARM test runs the linked binary with synthetic clock, GPIO and OCTOSPI
registers. It checks a matching ID, absent part, wrong ID and unexpected
clock. It observes no program or erase opcode. See the [software evidence](../evidence/09/storage-link.txt).

The controller uses indirect single-lane commands at a proposed 1 MHz
serial clock from reset SYSCLK divided by four. OCTOSPIM port 1 routes
PA4 to NCS, PB10 to CLK and PB1, PB0, PA7, PA6 to IO0–IO3. The
[STM32 alternate-function table](https://www.st.com/resource/en/datasheet/stm32u5a5rj.pdf#page=171)
and [OCTOSPI reference manual](https://www.st.com/resource/en/reference_manual/rm0456-stm32u5-series-armbased-32bit-mcus-stmicroelectronics.pdf)
support the register configuration. The six pins, clock and bus timing
still require physical verification.

Use the matching ELF to inspect `p/x g_boot` and `p/x g_nor`. A successful
software model has `g_boot.stage == 3`, `g_boot.error == 0`,
`g_nor.stage == 5`, `g_nor.error == 0` and packed
`g_nor.jedec_id == 0x1840ef`. The ID is packed in wire order with the first
byte in the low eight bits. `g_nor.first_bytes` records the first 16 bytes.
A missing device yields error 2, a different ID error 3 and a controller
or clock failure error 6. Save the report and PC before resetting.

After the [phase 06 bench checks](bench.md), inspect the unpowered unit,
confirm the fitted package and boot options, then run `minimal`. Run
`nor-diag` without other image services. Observe NCS, CLK and IO0–IO3
with a scope or logic analyzer. Compare the captured command bytes and
ID to `g_nor`. An all-FF ID or controller timeout leaves phase 09 open.
Read the proposed partition area before any erase or program procedure.
