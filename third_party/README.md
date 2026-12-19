# Offline firmware dependencies

Only the files named in [SHA256SUMS](SHA256SUMS) are vendored. Each source path
below its component directory matches the upstream tree. The device stack,
CDC-ACM class and STM32 DWC2 driver build directly with GCC. The native test
substitutes an in-memory controller. The `io-diag` image uses only the two
CMSIS header sets. The `minimal` image uses none of these files.
The HID class source is not in this subset. The [local-trigger controller](../docs/hid-lab.md)
is transport-independent; a future HID image needs a reviewed TinyUSB HID
class import and descriptor tests.

| Directory | Source | Included files and license |
|---|---|---|
| tinyusb | [TinyUSB 0.21.0](https://github.com/hathach/tinyusb/tree/dae3f9a366bfcddbf9dcf1b48d7500286a849539) | Device, CDC, no-OS and DWC2 subset, [MIT](tinyusb/LICENSE) |
| cmsis-u5 | [ST CMSIS Device U5 v1.4.3](https://github.com/STMicroelectronics/cmsis-device-u5/tree/624374fa1e21ca195d6f2102ac0caaa50d0ea4c8) | STM32U5A5, family and system headers, [Apache-2.0](cmsis-u5/LICENSE.md) |
| cmsis-core | [Arm CMSIS 6.2.0](https://github.com/ARM-software/CMSIS_6/tree/6f0a58d01aa9bd2feba212097f9afe7acd991d52) | Cortex-M33 and GCC headers, [Apache-2.0](cmsis-core/LICENSE) |
| newlib | GNU Arm toolchain | The compiler supplies memcmp, memcpy and memset. The [notices](newlib/COPYING.NEWLIB) come from the local Arch arm-none-eabi-newlib 4.6.0 installation. Check the applicable notices if changing toolchains. |

Run `(cd third_party && sha256sum --strict -c SHA256SUMS)` to check the
copies. For an update, review the revision, copy the required files unchanged,
compare them with the new upstream tree, update this table and regenerate
the manifest. Run the host tests, all four ARM builds and the emulations again.
