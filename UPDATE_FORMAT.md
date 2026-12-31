# Freslest USB Update Formats 2 and 3

## Freslest OS 1.6.6

Unpack the outer update collection on a computer. Leave each individual
ZIP intact. Copy the file for your installed OS profile or your active Doom
output to the root of a FAT16/FAT32 USB drive.

| Display | OS 1.6.6 | Doom 6.16 |
| --- | --- | --- |
| ILI9488 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

Only an existing **A/B v3** board can use these six packages. A/B v2 boards
need the [backup and migration operation](docs/1_6_6_TR.md) in
the installer (`Baslat.pyw` or `Freslest_Installer.exe`) first. Do not use USB or Wi-Fi to change layouts.
Wait for a healthy OS reboot before starting a Doom update. Doom has one
slot. Maintain power until verification and reboot finish.

Optional manifest `display` is `preserve` for OS, `lcd` or `vga` for Doom.
Explicit target inspection never falls back to another component. Runtime
inspection filters Doom by the current initialized display output. OS and LCD
Doom always require the same LCD board identity. An explicitly tagged VGA Doom
for the approved ILI9341 VGA build can also run on an ILI9488 OS when the actual
current output is VGA; it does not change the OS's LCD controller or settings.
Unknown boards, malformed/duplicate display tags and wrong output are rejected.
Packages without `display` keep the preceding board-strict legacy behavior.

Build locally with the [local packaging commands](docs/LOCAL_FIRMWARE_TR.md).
The OS manifest `freslest-update.json` uses `freslest-usb-update` format version
2 with minimum updater 2. Doom uses format version 3. Both require the
`freslest-s3-ab-v3` flash layout. The board identifier matches the underlying
ILI9341 or ILI9488 hardware. Every OS and Doom application includes the
NUL-terminated layout string at byte offset 288, immediately after the ESP
application descriptor. The on-device partition map, manifest and image
marker must agree. Changing only a ZIP label cannot migrate a board.

The OS image `firmware/freslest_os_s3.bin` is at most 0x400000 bytes and
must match project `freslest_os_s3`, ESP32-S3 chip ID 9, 16 MiB flash, the
descriptor version, the ESP segment checksum and the appended image digest.
The manifest covers the whole image with SHA-256. OS A and B begin at
0x100000 and 0x500000. A fresh setup writes A. The v3 journal uses NVS
key `journal3` so old slot state does not carry over from v2.

One manifest is accepted at ZIP root or under the complete project's root.
No archive is extracted to disk and no package field supplies a flash address.
ZIP local/central metadata, bounds, JSON keys, size, CRC and SHA are checked.
Stored and DEFLATE entries are supported; ZIP64, split/encrypted archives,
unsafe paths and duplicate relevant entries are rejected.

OS A/B are OTA_0/OTA_1, Doom is OTA_2. The updater explicitly selects the
non-running OS slot. It stages/validates before any erase, commits WRITING,
uses IDF OTA begin/write/end, hashes read-back, commits TRIAL and selects boot.
CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE is enabled in both builds. IDF changes
NEW to PENDING_VERIFY and an unconfirmed reboot to ABORTED; the old VALID OS
record remains available. Confirmation requires >=10 seconds and >=60 healthy
UI frames; a 45-second startup deadline rejects a stalled first boot.

Power loss during writing keeps the old OS. Loss/failure during the unconfirmed
first boot selects the previous valid OS at the next power-on. Accepted images
persist across later resets. FIRE offers a confirmed restore of the last
validated OS; only one previous version is kept, until the next update starts.
These checks do not detect every bug after startup confirmation.

Only known v2 or v3 maps and verified blank devices are accepted by the installer.
Format 2 updates OS and its updater, retaining Doom/WAD/user data.
SHA256 verifies integrity, not publisher identity. See README.md for OS steps.

## Native Doom extension (format 3)

The updated OS also recognizes `freslest-doom-update.json`. It requires
`format_version: 3`, `updater_min: 3`, and `target: "doom"`. The existing
format, board, layout, version and image-object fields retain their meanings.
The only image path is `firmware/freslest_doom_s3.bin`; its project must be
`freslest_doom_s3` and its maximum size is `0xe0000` bytes. No manifest selects
a flash address. The confirmed running OS validates the fixed `doom` OTA_2
partition at `0x20000`, stages and checks the whole image, writes with IDF OTA,
then checks a SHA256 readback. It restarts the same OS without changing the OS
update journal, previous-version pointer or boot selection.

Doom has a single slot. A failed or interrupted Doom write can leave Doom
unavailable until the ZIP is applied again; the confirmed OS remains available
to retry. WAD, filesystem and partition changes still require the PC installer.

## Optional combined ZIP on v3

`tools/make_doom_update_zip.py` can include both manifests and application
images in a single v3 ZIP. Choose the OS and Doom targets independently.
Neither target changes the partition table, WAD, LittleFS or save areas.
A combined ZIP cannot bootstrap an older flash layout.
