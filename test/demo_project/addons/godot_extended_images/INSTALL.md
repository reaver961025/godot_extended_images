# Installation
1. Copy `godot_extended_images/` into your Godot project's `addons/` folder.
2. Restart the editor.
3. `load("res://photo.avif")`, `.jxl`, `.heic`, `.heif`, `.qoi` all work.

## Supported formats
| Ext | Format | Library |
|-----|--------|---------|
| .avif | AV1 Image | libavif + dav1d |
| .jxl | JPEG XL | libjxl |
| .heic/.heif | HEVC Image | libheif + libde265 |
| .qoi | Quite OK Image | qoi (phoboslab) |

Built for Godot 4.3-4.7.
