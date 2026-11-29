# Third-party notices for the `test/` folder

This folder contains third-party material used **only for testing and
demonstration**. Each item keeps its own license; nothing here changes the
licensing of the addon source code in this repository.

| Component | Where in `test/` | Source | License |
|---|---|---|---|
| Godot demo project `2d/platformer` | `demo_project/` (game files, tiles, sprites, sounds, music) | [godotengine/godot-demo-projects](https://github.com/godotengine/godot-demo-projects) | MIT |
| Godot-MCP editor plugin + runtime autoload | `demo_project/addons/godot-mcp/` | [yanhuifair/Godot-MCP](https://github.com/yanhuifair/Godot-MCP) | AGPL-3.0 |
| AVIF test images | `demo_project/assets/images/*.avif` | [AOMediaCodec/libavif](https://github.com/AOMediaCodec/libavif) `tests/data/` | see libavif `LICENSE` |
| JPEG XL test files / photos | `demo_project/assets/images/*.jxl` | [libjxl/testdata](https://github.com/libjxl/testdata) + files encoded with libjxl for this test | CC-BY-4.0 (testdata) |
| HEIC/HEIF test images | `demo_project/assets/images/*.heic`, `*.heif` | [strukturag/libheif](https://github.com/strukturag/libheif) `tests/data/` | see libheif `COPYING` |
| QOI reference encoder | used to build `qoi_paris_photo.qoi` (not redistributed) | [phoboslab/qoi](https://github.com/phoboslab/qoi) | MIT |

Detailed per-file mapping: `demo_project/assets/images/CREDITS.md`.

Godot Engine itself (used to run the project) is MIT — https://godotengine.org
