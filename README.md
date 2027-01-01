# Freslest OS 1.6.6

[Freslest OS 1.6.6 and Doom 6.16](docs/1_6_6_TR.md) · Two 4 MiB OS slots on 16 MiB flash, Episode 1 and a backup-assisted Windows migration. **Do not install this version over A/B v2 using USB or Wi-Fi.** Physical testing is pending. [Previous VGA work](docs/1_6_5_TR.md) and older downloads retain their original versions.

> **1.6.1 SD and USB repair** builds on the [1.5.8 source](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/commit/d8a7b05053f901371f3745661847da8bdd6010b3) and 1.6. The three display profiles have local builds. Hardware testing is pending. Earlier downloads and checksums below still refer to their original releases. [Changes and verification (Turkish)](docs/1_6_1_TR.md)

**A desktop experience on a microcontroller.**

Freslest OS is a desktop-style embedded system for the **ESP32-S3 N16R8** (16 MB flash, 8 MB PSRAM). Explore a windowed desktop, play DOOM and NES games, manage files and connect peripherals — all on an ESP32-S3.

**Source version** [1.6.6](OS/CMakeLists.txt) · **Firmware** C/C++ · **SDK** ESP-IDF 5.4.4

[Published installers and USB updates](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/releases) · [1.5.8 checksums](DOGRULAMA.txt) · [Türkçe](README_TR.md) · [Report an issue](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/issues)

## Highlights

| Feature | What it does |
| --- | --- |
| FMUI | Windowed desktop, taskbar, Start menu and file manager |
| Graphics | ILI9488, ILI9341 and RGB332 VGA output |
| Games | DOOM and NES emulation support |
| Fres3Party | Self-hosted signed application distribution over USB or Wi-Fi |
| Manager & CoreBoost | Dual-core, RAM, PSRAM and task diagnostics |
| Connectivity | USB host peripherals, BLE keyboard/mouse and Wi-Fi |
| Updates | Signed Wi-Fi and USB updates, with recovery options |

Game data and additional hardware may be required. See [hardware requirements](#hardware-requirements).

## Quick start

1. Check that your board is ESP32-S3 N16R8 and choose an ILI9488, ILI9341 or VGA display.
2. Follow the [hardware and pin wiring guide](#pin-connections).
3. Extract the installer ZIP and open `Baslat.pyw` with Python 3.11 and Tk, or use the x64 installer for OS 1.6.6. Follow the [installation steps](#windows-installer).
4. On an existing A/B v2 board, select the explicit backup and migration operation. Only A/B v3 boards can use the new [USB updates](#usb-update).

Back up your files and game saves before flashing. Keep power connected while writing firmware.

[Installation and updates](#install-and-update) · [Pin connections](#pin-connections) · [Build from source](#build-the-board-firmware) · [USB viewer](#usb-screen-viewer)

## What's new in 1.5.8

Open an `.fsv` video from SD or USB in **Files**. Press **OK** to pause, **FIRE** to show the frame rate and **BACK** to return to the list. The local FPM2 loader supports the approved Card Craft 1.0.1 package. The VGA changes improve desktop redraws and pointer updates.

The [source used for the 23 December firmware](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/tree/2984e408b40e5ab05a31fdcff30ece0af537b14d) is preserved separately. The `main` branch also includes later SD and USB fixes. Published downloads have their own version numbers. Check the [original image sizes and hashes](DOGRULAMA.txt) before installing.

## Manager & CoreBoost

Open **Manager** from the desktop or Start menu. CoreBoost starts at boot. Automatic is the default profile. Manager shows per-core load, internal RAM, PSRAM and task diagnostics. The same window opens 3D Testing and Button Tester. [Release notes, build results and board tests (Türkçe)](docs/MANAGER_COREBOOST_TR.md)

## Desktop and connectivity

- **FMUI.** The desktop, taskbar, window controls and application list adapt to the active screen. Installed games also appear in Games.
- **Fres3Party.** Run your own signed app store with local accounts and no third-party sign-in. Pair it once over native USB in **Device manager → Connect device → Link store**. Use USB locally or Wi-Fi with your HTTPS domain. [Server setup and migration](fres3party/standalone/OKU-BENI.md)
- **Bluetooth.** BLE stores HID maps and bond-list buffers in PSRAM and checks the remaining internal RAM before pairing. It waits for 2,500 KiB of free PSRAM at startup and reconnects to remembered keyboards and mice.
- **Doom saves.** The Doom launcher exports verified `.dsg` saves to an SD card, USB drive or a PC over native USB. The original saves stay available in Doom.
- **Wi-Fi Update.** Once Wi-Fi and the clock are ready, the desktop checks for signed updates. Choose the target and confirm installation on the device.
- **Display and input.** VGA frame submission handles delayed DMA without blocking the shell. USB Boot HID releases held keyboard and mouse input on disconnect.

## Choosing a package

Use the matching Windows installer for first setup or migration. The six [USB updates](#usb-update) require a working A/B v3 installation. The local packages exclude game data, ROMs and external audio. Keep your own licensed copies. Prior releases have different flash maps.

## Firmware source code

The ESP32-S3 firmware sources are included directly in this repository:

| Source | Contents |
|---|---|
| [OS/freslest](OS/freslest) | Freslest OS C++ and Arduino entry point, apps, settings, NES integration, display, audio and input |
| [OS/components](OS/components) | Bundled and modified Arduino, LovyanGFX, TinyUSB, Nofrendo and other dependencies |
| [Doom](Doom) | ESP-IDF Doom project, PrBoom engine and ESP32-S3 platform code |
| [common](common) | Update package validation and flash writer |
| [fres3party](fres3party) | Standalone store, publisher accounts, web client and native USB transport |
| [frestore-server](frestore-server) | Optional personal OS publisher, legacy cards and OS update mirroring |
| [shared_components](shared_components) | Shared HID, OTA, VGA video and USB host components |
| [installer](installer) / [viewer](viewer) | Python sources for the separate Windows PC applications |

Start with [freslest.ino](OS/freslest/freslest.ino), [apps.cpp](OS/freslest/src/freslest/apps.cpp), or [Doom app_main.c](Doom/main/app_main.c). The board firmware is written in **C and C++**. The installer and viewer are separate PC tools.

### Build the board firmware

Use **ESP-IDF v5.4.4** and run this command from the repository root.

```sh
python tools/build_lcd_profiles.py
```

Install littlefs-python before building. The command stages OS and Doom for all three displays under `build/installer/firmware`. In 64-bit Windows Python 3.11 run `python build_windows.py --installer-only` after installing the build requirements. See the [local build guide](docs/LOCAL_FIRMWARE_TR.md) for staging and tests.

Desktop, VGA, LCD, USB input and OTA host checks live in `tests/`, `OS/tests/` and `Doom/tests/`. The full NES and Doom host runners require their game-data fixtures. Physical display, USB accessories and the two-router network require target-device testing.

## Hardware requirements

- ESP32-S3 N16R8 development board, **16 MB flash / 8 MB OPI PSRAM**
- **ILI9488 480×320**, **ILI9341 320×240** SPI TFT, or an RGB332 VGA setup
- Seven momentary buttons, wired **active-low** (between GPIO and GND)
- Optional: DFPlayer Mini and microSD, DHT11, VGA RGB332 resistor DAC, amplifier, single-cell battery with sensing divider, USB host peripherals

## Pin connections

These assignments use ESP32-S3 GPIO signal names.

### ILI9488 and ILI9341 TFT displays

| TFT signal | ESP32-S3 | Notes |
|---|---:|---|
| MOSI / SDI | GPIO11 | SPI data to screen |
| SCK / CLK | GPIO12 | SPI clock |
| CS | GPIO10 | Chip select |
| DC / RS | GPIO9 | Data/command |
| RST / RESET | GPIO8 | Shared with VGA D1 |
| LED / backlight control | GPIO41 | PWM to the existing MOSFET driver. Shared with VGA D0. |
| MISO / SDO | Not used | Leave disconnected |
| TFT touch CS / DO / IRQ | Not used | Touch is disabled |

Supply display power at the voltage specified by **your particular module** and connect grounds. Use the power and logic voltages specified for the breakout board.

### Physical buttons

| Button | ESP32-S3 | Other terminal |
|---|---:|---|
| UP | GPIO4 | GND |
| DOWN | GPIO5 | GND |
| LEFT | GPIO6 | GND |
| RIGHT | GPIO7 | GND |
| OK / USE | GPIO15 | GND |
| BACK / EXIT | GPIO16 | GND |
| FIRE / SHOOT | GPIO3 | GND |

Buttons are active-low. These seven assignments are Freslest-specific.

### Audio / DFPlayer Mini

| Connection | ESP32-S3 or destination | Notes |
|---|---|---|
| DFPlayer TX | GPIO17 (ESP RX) | Cross TX to RX |
| DFPlayer RX | GPIO18 (ESP TX) | Existing series resistor is **1 kΩ** |
| DFPlayer power | Suitable stable supply | Check the module's supply rating |
| DFPlayer GND | ESP32-S3 GND | Common ground required |
| NES / DOOM live effects output | GPIO21 | To the existing filter and amplifier circuit |

The DFPlayer handles recorded music/cues while GPIO21 provides live effects. An amplifier and proper interface are required for audio output.

### DHT11, battery monitor, USB

| Signal | ESP32-S3 | Notes |
|---|---:|---|
| DHT11 DATA | GPIO38 | Use the existing 3V3 pull-up or the module's built-in pull-up |
| DHT11 VCC | 3V3 | Common GND |
| DHT11 GND | GND | Common GND |
| Battery ADC | GPIO1 | Existing **100 kΩ / 47 kΩ** divider. Verify orientation and ADC voltage before wiring. |
| Native USB D− | GPIO19 | Prefer built-in USB/OTG connector |
| Native USB D+ | GPIO20 | Prefer built-in USB/OTG connector |

Connect the battery sense input through the correctly oriented voltage divider and use an appropriate protected battery supply and charging circuit. USB connector roles vary by operating mode.

### VGA RGB332 and shared pins

VGA targets 640×480 at 59.94 Hz and a 25.175 MHz pixel clock. Freslest Desktop uses a 640×480 canvas. VGA uses GPIO41/8/13/14/2/42/40/39 for D0–D7 and GPIO47/48 for HSYNC/VSYNC. Isolate shared LCD and SD lines in hardware as required by the wiring table. [VGA wiring and resistors](VGA_DISPLAY_TR.md)

[VGA color tests, timing and memory comparison for 1.6.6 (Turkish)](docs/VGA_1_6_6_TR.md)

| ESP32-S3 Pin | RGB332 Signal | Series Resistor | VGA Pin |
| :--- | :--- | :--- | :--- |
| GPIO39 | RED R2 | 510 Ω + 47 Ω | 1 (RED) |
| GPIO40 | RED R1 | 1 kΩ | 1 (RED) |
| GPIO42 | RED R0 | 2.2 kΩ | 1 (RED) |
| GPIO2 | GREEN G2 | 510 Ω + 47 Ω | 2 (GREEN) |
| GPIO14 | GREEN G1 | 1 kΩ | 2 (GREEN) |
| GPIO13 | GREEN G0 | 2.2 kΩ | 2 (GREEN) |
| GPIO8 | BLUE B1 | 680 Ω | 3 (BLUE) |
| GPIO41 | BLUE B0 | 1.5 kΩ | 3 (BLUE) |
| GPIO47 | HSYNC | Direct | 13 (HSYNC) |
| GPIO48 | VSYNC | Direct | 14 (VSYNC) |
| GND | Ground | Direct | 5, 6, 7, 8, 10 (GND) |

**Do not connect RGB GPIO pins directly to a VGA monitor or television input.** Never connect GPIO pins to VGA pin 9 (+5 V).

The table shows the default eight-bit adapter. For a three-wire adapter on GPIO39, GPIO40 and GPIO42, select **Custom → VGA → RGB111** in the installer. A full installation writes the GPIO configuration. USB and Wi-Fi updates preserve it. [GPIO and recovery guide](docs/INSTALLER_GPIO_TR.md)

### microSD

Insert a FAT16/FAT32 microSD card before powering on to install apps from Fres3Party or export Doom saves.

| SD-SPI signal | ESP32-S3 | Notes |
| --- | --- | --- |
| MOSI / DI | GPIO11 | Shared with TFT MOSI |
| SCK / CLK | GPIO12 | Shared with TFT SCK |
| MISO / DO | GPIO46 | Boot strapping pin |
| CS | GPIO0 | Open drain. High at reset for normal flash boot |

An SD module that pulls GPIO46 high during reset can block ROM download mode. [ESP32-S3 boot mode](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html) · [SD pull-up requirements](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

## Install and update

### Windows installer

1. Save a separate copy of important files and game saves. Close serial applications. Open `Baslat.pyw` or `Freslest_Installer.exe` for OS 1.6.6 and choose **Türkçe** or **English**.
2. Select **ILI9488**, **ILI9341** or **VGA**, re-enter any custom GPIO assignments and choose the ESP32-S3 COM port.
3. On A/B v2 choose **A/B v2 → v3 migration with full backup**. Choose a private folder for the 16 MiB backup. The unencrypted file may contain Wi-Fi settings and commercial game data. Keep the original file offline. Use normal setup on an empty board or a verified v3 board. Keep power connected. The migration is not atomic.

The installer preserves existing NVS, LittleFS and save slots. It can restore these three areas from a verified backup of the same board. Migration converts a compatible v2 WAD locally. For first setup, place your compatible `doom_flash.wad` alongside the EXE to enable Doom. Without it, a blank board can run the OS alone. Keep the existing DFPlayer SD card. See [migration and interruption handling](docs/1_6_6_TR.md).

### USB update

On an **A/B v3** board, extract the outer USB archive on a computer. Copy the matching inner ZIP **without extracting it** to the root of a FAT16/FAT32 USB drive.

| Profile | Resolution | OS 1.6.6 | Doom 6.16 |
| --- | --- | --- | --- |
| ILI9488 | 480 × 320 | `OS88.ZIP` | `DOOM88.ZIP` |
| ILI9341 | 320 × 240 | `OS41.ZIP` | `DOOM41.ZIP` |
| VGA | 640 × 480 | `OSVGA.ZIP` | `DOOMVGA.ZIP` |

Choose **USB Update** and confirm the package. Keep the board powered through reboot. Select the OS file by the installed firmware profile and the Doom file by the active output. For example, an ILI9488 system displaying on VGA uses `OS88.ZIP` for the OS and `DOOMVGA.ZIP` for the game. [USB update format](UPDATE_FORMAT.md)

### Wi-Fi update

On A/B v3, **Wi-Fi Update** accepts compatible images on a matching channel. Check the target, hardware and version before confirming. The existing v2 service has not been migrated. Changing flash layout requires the Windows installer.

## USB Screen Viewer

- **USB/UART COM.** Connect the viewer through the programming port to keep native USB/OTG available for host peripherals.
- **Native USB CDC.** Enable **Settings → Display → USB PC Viewer**, confirm and restart. This dedicates native USB to the viewer device role.

Use **Fit** to show the whole screen. Frame throughput depends on the port and connection mode. [USB connection modes](NATIVE_USB.md)

## Develop for Freslest OS

- [Freslest Package Manager (FPM)](https://github.com/yunusaay211-create/freslest-package-manager-fpm) — companion packaging project. Check its own documentation for supported formats and current limitations.
- [Fres3Party source and deployment](fres3party) — application distribution infrastructure.
- [Report bugs or suggest features](https://github.com/yunusaay211-create/Freslest-OS-ESP32S3/issues) — include the OS version, board, display profile, steps to reproduce and any relevant logs.

Firmware is built locally; GitHub Actions is not used to compile firmware. If you want to contribute, start by discussing the proposed change in Issues.

## Publishing and license

Include attribution for Doom port code, bundled libraries and third-party assets. Verify redistribution rights for any ROM, WAD and audio files before publishing. Share SHA-256 sums and record physical board tests separately from local software tests.

Project licensing is pending review of the code and bundled dependencies.
