# Freslest OS changes

## 1.6.5 · VGA Color & Scaling Fix

- Paint black VGA surfaces at the source while retaining the LCD theme and genuine green palette entries.
- Preserve native desktop addressing and Doom’s 2× fit. Match fractional sampling to dirty regions, pointer hotspots and drag outlines.
- Show recent app memory changes and 1, 6 and 24 hour checkpoints in Manager. Reduce internal static allocations and reuse a single updater workspace.
- Pair with Doom 6.15. Release graphics memory after the presenter stops and use the indexed renderer’s actual dimensions for its scratch buffers.
- Keep the A/B v2 flash layout, WAD, saved games, pin assignments and FSV format unchanged.

[Local builds and hardware checks in Turkish](docs/1_6_5_TR.md) · [Previous OS 1.6.3 and Doom 6.13 notes](docs/1_6_3_TR.md)
