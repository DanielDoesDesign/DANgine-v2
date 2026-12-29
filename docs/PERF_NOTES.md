# Performance notes (seen during MCP checks, not yet looked into)

Frame-rate drops and slow spots noticed while testing other work. They are noted here and left alone:
the user decides when to work on them. Newest first. Each note gives the build, the level, the numbers
and what else was going on.

## 2026-12-29: Squadfare at about 43 fps in small_test_arena (hidden window)

**Cause found (the user):** the flow-field overlay (`ff_debug`). Its gradient arrows made one line mesh
per colour, about 600 draws a frame. Fixed: one batched line mesh with vertex colours, flat arrows. On
flatland war, hidden, with `ff_debug 1` (625 arrows, 2145 lines): 183 fps against 186 off, frame 5.8 ms,
`debug views` 0.5 ms; the draw flush no longer shows in the profile.

- Debug build, `squadfare.exe --hidden +sf_menu 0 +sf_start_level small_test_arena`, port 7791.
- Earlier the same day the same run showed about 220 fps (`status engine`). After a rebuild (the HUD
  panels, `screenLayerPixels`) it held at 38–47 fps.
- `ui_high_res 0` / `1` made no difference (39 vs 43 fps): the high-resolution weapon panel is not it.
- The profile over 170 frames: frame 25.4 ms average (p95 37 ms, worst 49 ms). The largest zones:
  - `debug draw / draw flush`: 11.8 ms average, 24 ms max;
  - `render / game render / hud`: 4.7 ms average, 10 ms max (both HUD panels, the overlays, the drawn
    screens);
  - `debug views / aim prediction`: 3.1 ms in the worst frame;
  - `present / swap wait`: 3.6 ms average.
- Blockbench (with its GPU process) was open at the time. The machine is ARM64 with GL through the
  D3D12 layer.
- Also: the first MCP call after start timed out once (60 s) while the level was loading.
