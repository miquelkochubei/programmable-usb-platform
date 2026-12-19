# Read-only mass-storage lab image

`msc-lab` exposes one USB Mass Storage Bulk-Only Transport interface with a
synthetic 64 KiB FAT12 volume. It uses the TinyUSB MSC class and the same
board clock, PHY and interrupt path as `usb-diag`. The contents are generated
from constants in internal firmware Flash. The image never initializes or
reads the external NOR and has no mutable backing store.

The single `README.TXT` file has SHA-256
`65ddb867a7a72c201ce1a8c0926be3f91d6748b394d58ff00c27746b53044a75`.
This is a fixture hash, not a firmware or volume hash. The volume label is
`REV0LAB`. The default lab identity is `CAFE:4004`; it is provisional and
must be replaced before distribution outside an isolated test host. The
descriptor declares a provisional 100 mA and no remote wakeup.

`MODE SENSE(6)` reports write protection. `WRITE(10)` fails with a data
protection sense and never calls a storage writer. The application callback
also rejects any direct write. `READ(10)` rejects invalid LUNs, LBAs and
offsets before copying bytes. The fixture contains no host-supplied content
or attack payload.

## Software evidence

```bash
./tools/check.sh msc-lab
./tools/check.sh host
/usr/bin/python3 -B tests/arm/check_image.py build/msc-lab --image msc-lab --emulate
build/host/test_msc_usb --dump > /tmp/rev0-msc-lab.img
fsck.fat -nv /tmp/rev0-msc-lab.img
```

The native test uses the actual TinyUSB class and an in-memory controller at
full and high speed. It reads the boot sector, both FATs, the directory and
the data sector through `READ(10)`. It also checks the write-protect bit,
failed `WRITE(10)` status and unchanged file bytes. `fsck.fat -nv` checked
the generated image without modifying it. Cortex-M33 emulation checks the
linked image's startup and USB initialization failure stages. These checks
do not establish that the physical USB path enumerates or that a host mounts
the volume.

## Physical experiment after phase 08

Use an isolated host after `usb-diag` has passed, with the same port and
current budget. Record the device and interface authorization, driver
binding, mount decision, file hash, write refusal and policy event as
separate observations. A file browser's displayed volume is not proof that
the file was read; a failed write dialog is not proof that the device rejected
`WRITE(10)`. Keep the full host log and the exact firmware hash. The
[security plan](security-research.md) defines the comparison and verdict.

This image is a controlled policy fixture. It is not an update or data
exchange channel. A writable mass-storage profile would need a separate
design and threat review.
