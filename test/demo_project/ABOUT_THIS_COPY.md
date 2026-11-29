# About this copy

This directory is a **test harness copy** of the official Godot demo
[`godotengine/godot-demo-projects` → `2d/platformer`](https://github.com/godotengine/godot-demo-projects/tree/master/2d/platformer)
(MIT licensed), used to validate the `godot_extended_images` addon inside a
real, complete game project rather than an empty sandbox.

What was added on top of the original demo:

| Addition | Purpose |
|---|---|
| `addons/godot_extended_images/` | The addon under test (GDExtension descriptor; binaries via `install_addon_binary.sh`) |
| `addons/godot-mcp/` | [yanhuifair/Godot-MCP](https://github.com/yanhuifair/Godot-MCP) editor plugin + runtime autoload `godot_mcp_runtime` (registered in `project.godot`) so an MCP client can drive the editor and the running game |
| `scenes/image_gallery.tscn` / `image_gallery.gd` | Gallery scene that loads every test image, reports format/depth/animation metadata, pages with ←/→, plays animated files with real frame durations (SPACE) and saves screenshots |
| `assets/images/` | 19 real AVIF / JPEG XL / HEIC-HEIF / QOI images + 1 intentionally truncated AVIF (see `assets/images/CREDITS.md`) |

Nothing from the original demo was modified except `project.godot`
(one autoload line and the editor plugin entry) — the platformer itself runs
untouched as the main scene, proving the addon coexists with a real game.

Original demo README follows below.

---

