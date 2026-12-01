# Real-project test: demo game + gallery of every supported format

> **ES:** Este directorio contiene el test del addon sobre un proyecto real:
> la demo oficial de plataformas de Godot con el addon activado, una galería
> con imágenes reales de cada formato, los scripts que operan Godot vía MCP
> y las capturas de pantalla de la ejecución. Informe completo (español):
> [`TEST_REPORT_es.md`](TEST_REPORT_es.md).

This directory lets anyone reproduce the end-to-end validation of
`godot_extended_images` **inside a real Godot project**:

- **Base project:** the official [2D platformer demo](https://github.com/godotengine/godot-demo-projects) (MIT) — a complete,
  playable game (tilemap, physics, enemies, music) — with the addon enabled
  on top, unmodified.
- **Gallery scene:** `scenes/image_gallery.tscn` loads 19 real AVIF / JPEG XL /
  HEIC-HEIF / QOI images + 1 deliberately truncated AVIF, logs
  dimensions / pixel format / bit depth / HDR / animation metadata, writes
  `user://gallery_report.json`, pages with ←/→ and plays animated files with
  their real frame durations (SPACE).
- **MCP automation:** `scripts/mcp_flow.py` drives the editor and the running
  game through [yanhuifair/Godot-MCP](https://github.com/yanhuifair/Godot-MCP)
  (386 tools): `launch_editor`, `run_project`, `runtime_get_tree`,
  `runtime_input`, `runtime_freeze` + `runtime_step`, `runtime_screenshot`, …

| Page 1 (AVIF) | Page 2 (HEIC + 16-bit JXL) | Page 3 (JXL + QOI + reject) |
|---|---|---|
| ![gallery page 1](screenshots/02_galeria_pagina1_via_MCP.png) | ![gallery page 2](screenshots/03_galeria_pagina2_16bit.png) | ![gallery page 3](screenshots/04_galeria_pagina3.png) |

v1.3.0 re-captures of the same pages (ICC badges + 21 files):

| Page 1 — AVIF + ICC | Page 2 — HEIC + JXL | Page 3 — JXL + QOI + reject |
|---|---|---|
| ![v130 page 1](screenshots/12_v130_galeria_pagina1_icc_badges.png) | ![v130 page 2](screenshots/23_v130_galeria_pagina2_heic.png) | ![v130 page 3](screenshots/24_v130_galeria_pagina3_jxl_qoi.png) |

| Animated 12-bit AVIF | Animated JPEG XL |
|---|---|
| ![anim 12-bit](screenshots/05_animacion_avif_12bit_via_MCP.png) | ![anim jxl](screenshots/06_animacion_jxl_traffic_via_MCP.png) |

## Layout

```
test/
├── README.md                ← this file
├── TEST_REPORT_es.md        ← full test report (Spanish)
├── THIRD_PARTY_NOTICES.md   ← licenses of everything vendored here
├── demo_project/            ← the Godot project (demo + addon + gallery)
│   ├── install_addon_binary.sh   ← fetches the addon binaries (not in git)
│   └── assets/images/CREDITS.md  ← provenance of every image
├── scripts/                 ← automation (MCP client + flows, image sources)
├── evidence/                ← gallery_report.json + raw MCP session logs
└── screenshots/             ← captures from the real run
```

## Quick start (manual)

1. `cd demo_project && ./install_addon_binary.sh` (needs curl/unzip; installs
   the v1.2.1 binaries into `addons/godot_extended_images/bin/`)
2. Open `demo_project/` with **Godot 4.3–4.7**.
3. Run the gallery scene (`scenes/image_gallery.tscn`) — or the platformer
   itself (main scene). Controls: ←/→ pages, SPACE animation mode, S screenshot.

## Automated run (MCP)

Requirements: `node >= 18`, a display with real rendering (software is fine,
e.g. `Xvfb :99 -screen 0 1920x1080x24`), `python3`.

```bash
Xvfb :99 -screen 0 1920x1080x24 &
export GODOT_PATH=/path/to/Godot_v4.x_linux.x86_64
export DISPLAY=:99
cd test/scripts
python3 mcp_flow.py            # 18-step end-to-end (editor + gallery + game)
python3 mcp_flow_gameplay.py   # documentation screenshots incl. gameplay
```

The server is started automatically (`npx -y @yanhuifair/godot-mcp`, or point
`GODOT_MCP_SERVER_JS` at a local `dist/index.js`). Everything the client and
server exchange is logged to `/tmp/mcp_session.log`; a full session from the
run that produced the screenshots is stored in [`evidence/`](evidence/).

## Results of the runs this folder documents

- **19/21 files load and render** in the real editor + runtime (v1.3.0 run,
  21 files after adding the two wide-gamut ones); the 2 rejects are a
  deliberately truncated AVIF and a malformed no-ispe AVIF from libavif's
  own test suite — both rejected with clear library messages.
- 10-bit AVIF → `RGB16`; 12-bit animated AVIF → `RGBA16` (plays in color);
  irot orientation applied (512×256 shown as 256×512); 16-bit JXL → `RGB16`;
  PQ HDR gradient → `RGB16`; animated JXL plays 4 frames × 3 s.
- **Color management (v1.3.0):** ICC profiles detected on the AVIF photo,
  both HEICs and every JXL; files with a non-sRGB profile are converted
  (badge `ICC→sRGB` in the gallery UI). Numeric verification
  (headless A/B runs, see `scripts/` note below): a real photo re-expressed
  in Display-P3 and BT.2020 with the crafted ICC embedded decodes back to
  the original sRGB pixels with **max error 1–2/255**; skcms agrees with
  lcms (PIL) on the extracted ICC bytes to **0–1/255**; PQ/HLG HDR files
  are byte-identical to the conversion-off run (by design).
- **In-game formats (v1.3.0b):** the platformer's OWN sprites were
  converted — player → `robot.jxl` (lossless), coins → `coin.avif`
  (≤2/255), bullets → `bullet.qoi` (lossless), a level tree →
  `tree_1.heic` (lossless) — with 6 scene references repointed. The game
  then plays via MCP with real input (walk/jump/shoot, freeze/step):
  `screenshots/17…22_ingame_*.png`. Runtime terminal output and the editor
  log were scanned for errors: only the known environment noise
  (ALSA/V-Sync), zero addon-related lines. See
  [`TEST_REPORT_es.md`](TEST_REPORT_es.md) §8 — including the harness bug
  this round uncovered (physical vs logical keycode in `runtime_input`;
  earlier rounds' platforming input never actually reached the player;
  fixed in the local Godot-MCP fork).
- The addon coexists with a full real game: the platformer runs normally with
  the extension loaded (see `screenshots/10…11_juego_real_plataformeo*.png`
  and `16_v130_juego_real.png`).
- The v1.2.1 round caught a real release blocker (v1.2.0 binaries failed to
  `dlopen` in a real editor — brotli link order). Details in
  [`TEST_REPORT_es.md`](TEST_REPORT_es.md).

## Regenerating the test material

`scripts/fetch_test_images.sh` re-downloads the real source images (libavif /
libjxl testdata / libheif test suites) and `scripts/make_real_jxl.py` re-encodes
the JPEG XL photos with libjxl. The wide-gamut color files
(`jxl_paris_p3_icc.jxl`, `jxl_paris_2020_icc.jxl`) and their crafted
Display-P3/BT.2020 ICC profiles were generated with the scripts described in
[`TEST_REPORT_es.md`](TEST_REPORT_es.md) (section v1.3.0). Provenance and
licenses:
[`demo_project/assets/images/CREDITS.md`](demo_project/assets/images/CREDITS.md)
and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
