# Freslest OS changes

## 1.6.6 · Episode 1 and 4 MiB OS slots

- Pair with Doom 6.16. Verify the nine maps, both E1M3 exits, E1M8 finale and compatible E1 saves. Preserve original save slots and reject unsupported maps.
- Convert a matching user-owned WAD locally to 4,042,224 bytes. Distribute the engine without commercial game data, audio or ROMs.
- Reserve 4 MiB for each OS slot and 4 MiB for the WAD on A/B v3. Preserve the Doom, NVS, LittleFS and save addresses and capacities.
- Require the v3 layout in USB, Wi-Fi, recovery and boot handoff checks. Use the Windows installer for [backup and migration](docs/1_6_6_TR.md). Existing v2 boards cannot use an in-place OTA upgrade.
- Software tests cover all displays. Physical testing remains pending.

## 1.6.5 · VGA Color & Scaling Fix

- Paint black VGA surfaces at the source while retaining the LCD theme and genuine green palette entries.
- Preserve native desktop addressing and Doom’s 2× fit. Match fractional sampling to dirty regions, pointer hotspots and drag outlines.
- Show recent app memory changes and 1, 6 and 24 hour checkpoints in Manager. Reduce internal static allocations and reuse a single updater workspace.
- Pair with Doom 6.15. Release graphics memory after the presenter stops and use the indexed renderer’s actual dimensions for its scratch buffers.
- Keep the A/B v2 flash layout, WAD, saved games, pin assignments and FSV format unchanged.

[Local builds and hardware checks in Turkish](docs/1_6_5_TR.md) · [Previous OS 1.6.3 and Doom 6.13 notes](docs/1_6_3_TR.md)
