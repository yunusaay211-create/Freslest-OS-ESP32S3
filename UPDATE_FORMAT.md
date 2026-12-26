# Freslest USB Update Formats 2 and 3

## Freslest OS 1.5.8

Unpack the outer update collection on a computer. Leave each individual
ZIP intact. Copy the file for your installed OS profile or your active Doom
output to the root of a FAT16/FAT32 USB drive.

| Display | OS 1.5.8 | Doom 6.11 |
| --- | --- | --- |
| ILI9488 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

The original 1.5.8 USB bundle contains the three OS updates. Doom files
are distributed separately. Wait for a successful reboot before starting another update.
The OS uses two A/B slots. Doom uses one slot, so keep power connected
until writing finishes. See the [installation guide](docs/UPDATE_1_5_8_TR.md).

Optional manifest `display` is `preserve` for OS, `lcd` or `vga` for Doom.
Explicit target inspection never falls back to another component. Runtime
inspection filters Doom by the current initialized display output. OS and LCD
Doom always require the same LCD board identity. An explicitly tagged VGA Doom
for the approved ILI9341 VGA build can also run on an ILI9488 OS when the actual
current output is VGA; it does not change the OS's LCD controller or settings.
Unknown boards, malformed/duplicate display tags and wrong output are rejected.
Packages without `display` keep the preceding board-strict legacy behavior.

Build the current six single-target packages locally with
`tools/local_fpm_usb.py` using the [local commands](docs/UPDATE_1_5_8_TR.md#yerel-derleme).
Older multi-target ZIPs have separate compatibility rules below.

The following sections document the unchanged integrity and write rules.

Identity: format freslest-usb-update, format_version 2, updater_min 2,
board esp32s3-n16r8-ili9488-buttons, layout freslest-s3-ab-v2.
Version matches the ESP descriptor. Image: firmware/freslest_os_s3.bin,
maximum 0x1b0000 bytes, whole-file SHA256, project freslest_os_s3, chip ID 9,
16 MB flash, valid ESP segment checksum and appended image digest.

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

The first transition from layout v1/4.x requires the complete PC installer.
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

## One ZIP for installed older OS versions

`python tools/make_doom_update_zip.py --os OS.bin --doom Doom.bin --output Update.zip`
creates a VGA package containing both manifests and both application images.
The OS image must carry `FRESLEST_UPDATE:OS_AND_DOOM_V3`. The old updater reads
only `freslest-update.json` and installs that OS using its existing A/B rules.
After the new OS has opened normally and confirmed startup health, selecting
the same ZIP again installs Doom. The new updater prefers the distinct Doom
manifest whenever present; a malformed or duplicate Doom manifest fails the
package rather than falling back to an OS write. Standalone legacy format-2 OS
ZIPs remain supported.

Copy the ZIP, unopened, to the USB drive root. Select it in **Freslest Update**.
For an older OS, complete the first OS update and healthy restart, then open
**Freslest Update** and select the same ZIP a second time for Doom. The full
Windows installer with the VGA profile installs both images in one operation.
