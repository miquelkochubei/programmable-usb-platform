# External NOR storage preparation

The intended U3 is a W25Q128JV with a 16 MiB array, 256-byte pages and
4 KiB sectors. The [Winbond datasheet](https://datasheet.lcsc.com/datasheet/pdf/cf3e7cd7501b4484ab05b628ac6261a9.pdf)
describes JEDEC ID `EF 40 18`, write enable, the busy bit, page wrap and
erase timing. The [STM32 reference manual](https://www.st.com/resource/en/reference_manual/rm0456-stm32u5-series-armbased-32bit-mcus-stmicroelectronics.pdf)
describes OCTOSPI indirect mode. The fitted device and its contents still
need inspection on REV0.

## Implemented core

The [NOR interface](../firmware/stm32/storage/nor.h) accepts a bus adapter
for six single-lane commands. It reads the full ID before enabling writes.
Programming is limited to one page without crossing its boundary. Erase
requires a 4 KiB aligned address. A write submits an operation and later
calls to `nor_poll` read status register 1. Program and sector erase have
20 ms and 1,000 ms software deadlines. An I/O error or timeout disables
further writes until re-identification and explicit authorization.

Only the proposed final four sectors pass the write range check. The
[model](../tests/host/test_storage.c) starts erased, programs bits only from
1 to 0, models write enable and busy times, and can interrupt a command
partway through. The interface compiles for the Cortex-M33. The [read-only board probe](nor-diag.md)
uses OCTOSPI1 indirect mode at a nominal 1 MHz serial clock. Its register
sequences pass synthetic Cortex-M33 emulation. Physical clock, pin levels
and flash contents remain unmeasured. No diagnostic enables physical writes.

| Proposed address range | Size | Purpose |
|---|---:|---|
| `0x000000` to `0xFFBFFF` | 16,760,832 bytes | Unassigned. No write access through this interface. |
| `0xFFC000` to `0xFFDFFF` | 8 KiB | Future bounded physical test area |
| `0xFFE000` to `0xFFEFFF` | 4 KiB | Configuration slot A |
| `0xFFF000` to `0xFFFFFF` | 4 KiB | Configuration slot B |

These addresses are a proposal. Phase 09 must establish fitted identity,
confirm that these sectors contain no data to preserve, and approve the
exact test region before enabling physical writes. Reading JEDEC ID and
contents is the first board operation.

## Configuration record

The [configuration store](../firmware/stm32/storage/config.c) uses the first
256-byte page of each slot. It accepts up to 224 opaque payload bytes. The
caller supplies defaults when neither slot has a valid record. It stores a
format version, a 32-bit sequence and CRC-32 for accidental corruption
checks. The last byte is programmed to zero in a separate command as the
commit marker. On update, the inactive slot is erased, written, read back,
committed and read back again. The previous slot is retained. Each call to
`config_step` advances one bounded stage so a USB or local input loop can
continue serving other work between flash status polls.

| Offset | Length | Field |
|---:|---:|---|
| 0 | 4 | ASCII `CFG1` |
| 4 | 2 | Format version 1, little endian |
| 6 | 2 | Payload length |
| 8 | 4 | Sequence, little endian |
| 12 | 4 | CRC-32 of bytes 0–11 followed by the declared payload |
| 16 | 224 | Payload area, unused bytes erased |
| 240 | 15 | Reserved and erased |
| 255 | 1 | Commit marker, `00` for a complete record |

The host tests restart the service during erase, page write and commit,
including partial command effects. They check that the most recent
complete record is selected. CRC or format damage causes fallback to the
other slot or caller defaults. This layout provides two copies and an
atomic switch for a small, infrequently changed setting. LittleFS would
add wear distribution, directories and recovery machinery for larger or
frequently changed data. Select a filesystem after measuring the storage
use and update frequency. CRC-32 detects accidental damage and does not
authenticate configuration.

Run `./tools/check.sh host` and inspect the `storage.*` tests. The [software
evidence](../evidence/09/storage-link.txt) records current results. Physical phase 09 remains pending.
