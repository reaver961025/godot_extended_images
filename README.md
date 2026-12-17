# godot_extended_images

[![Build](https://github.com/reaver961025/godot_extended_images/actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

Godot 4.3–4.7 **GDExtension** that adds native loading of modern image
formats not supported by the engine out of the box:

| Format  | Extension(s)      | Decoder              | Encoder            |
|---------|-------------------|----------------------|--------------------|
| AVIF    | `.avif`           | libavif + dav1d      | **v2.1: libaom**   |
| JPEG XL | `.jxl`            | libjxl               | **v2: libjxl**     |
| HEIC    | `.heic` / `.heif` | libheif + libde265   | -                  |
| QOI     | `.qoi`            | qoi (header)         | **v2: qoi**        |

Once installed, `load("res://photo.heic")` works in GDScript and the
FileSystem dock shows thumbnails, just like PNG.

## Status

v2.2.0 — minimal export surface: both binaries now export only the
GDExtension entry point (the Windows DLL shipped 294 thirdparty symbols
before; the Linux .so packed 318 in its dynamic table). Same encoders as
v2.1.0 — AVIF encode (vendored libaom, still + animated, lossless
pixel-exact at quality 100 via YUV 4:4:4 identity), animated JPEG XL
encode, ICC passthrough on encode for JXL and AVIF.
`ExtendedImageFormat` has 10 methods; loops semantics match
`ExtendedImageInfo.loop_count` on decode.

v2.0.0 — the add-on now WRITES, not just reads: JPEG XL and QOI encoders
(`ExtendedImageFormat.encode_jxl_to_buffer / save_jxl`,
`encode_qoi_to_buffer / save_qoi`) with bit-exact lossless round-trips on
RGB8/RGBA8, RGB16/RGBA16 and RGBH/RGBAH (float HDR), plus
`ExtendedImageInfo.get_animated_texture()` for ready-made `AnimatedTexture`s.
Opaque JXL/QOI sources now decode as RGB8 (not force-fed RGBA8).

v1.3.0 — color management: files carrying an ICC profile or CICP/nclx
description (Display P3, BT.2020, gamma 2.2/2.8, …) are converted to sRGB
with skcms, so photos render with correct colors; `ExtendedImageInfo`
exposes the raw ICC bytes via `get_icc_profile()`, gated by
`extended_images/icc_conversion` (default on). From v1.4.0 you can opt into
HDR tone mapping with the `extended_images/hdr_tone_map` setting (default
off): PQ/HLG sources are mapped to 8-bit display-referred sRGB instead of
passing through. On top of v1.2.x — fidelity: 16-bit/HDR output for AVIF and
JXL (half-float `RGBH`/`RGBAH` or `RGB16`/`RGBA16`, gated by
`extended_images/hdr_output`), EXIF orientation applied for AVIF/JXL/HEIC,
and animations exposed through the `ExtendedImageInfo` class (all frames,
per-frame durations, loop count).
The extension compiles and links cleanly on Linux x86_64 for both
template_debug and template_release (verified by full CMake + Ninja
builds). Windows builds are produced by CI. See
[CHANGELOG.md](CHANGELOG.md) for the full release notes and
[docs/PLAN_LIMITACIONES_v2.md](docs/PLAN_LIMITACIONES_v2.md) for the
roadmap.

## Build (Linux)

```bash
pip install --user cmake ninja meson
sudo apt install build-essential nasm
./scripts/build-linux.sh release
# → bin/linux/libgodot_extended_images.linux.template_release.x86_64.so
```

If `nasm` is missing, pass `AVIF_DAV1D_DISABLE_ASM=ON` (slower AVIF
decoding, no assembly). The build script auto-detects this.

## Cross-compile for Windows

```bash
./scripts/build-windows.sh release
# Set LLVM_MINGW_ROOT to your LLVM-MinGW install if not at the default path.
```

## macOS (on a Mac)

```bash
brew install cmake ninja meson nasm
./scripts/build-macos.sh release x86_64 arm64    # universal binary
```

## Install the addon in a Godot project

1. Download `godot_extended_images_addon.zip` from the latest
   [Release](../../releases).
2. Unzip it into your project's `addons/` folder.
3. Enable the plugin in **Project → Project Settings → Plugins**.
4. Restart the editor.

## Tested in a real project

The [`test/`](test/) directory contains the validation harness used before
each release: the **official 2D Platformer demo** with the addon enabled, a
gallery scene with **21 real AVIF / JPEG XL / HEIC / QOI images** (incl. two
wide-gamut files with crafted ICC profiles +1 deliberately corrupt), and
automation scripts that drive the editor and the running game through the
[Godot-MCP](https://github.com/yanhuifair/Godot-MCP) MCP server
(`launch_editor`, `run_project`, `runtime_input`, `runtime_freeze`/`step`,
`runtime_screenshot`, …). Captures from the actual runs, one per format:

**Gallery scene** (editor-identical pipeline, ICC badges, HDR/16-bit):

| AVIF — page 1, ICC badges | HEIC + 16-bit JXL — page 2 | JXL + QOI + corrupted reject — page 3 |
|---|---|---|
| ![gallery page 1 AVIF](test/screenshots/12_v130_galeria_pagina1_icc_badges.png) | ![gallery page 2 HEIC JXL](test/screenshots/23_v130_galeria_pagina2_heic.png) | ![gallery page 3 JXL QOI](test/screenshots/24_v130_galeria_pagina3_jxl_qoi.png) |

| Animated AVIF 12-bit (playing) | Animated JXL (playing) |
|---|---|
| ![animated AVIF 12-bit](test/screenshots/14_v130_anim_12bit.png) | ![animated JXL](test/screenshots/15_v130_anim_jxl.png) |

**The game's own sprites in all four formats** (v1.3.0b: player → JXL,
coins → AVIF, bullets → QOI, level trees → HEIC, played with real input):

| JXL player walking past HEIC trees | QOI bullet fired at AVIF coins | JXL player + AVIF coins, further in |
|---|---|---|
| ![in-game JXL robot walking](test/screenshots/17_ingame_andando_robot_jxl_enemigos.png) | ![in-game QOI bullet](test/screenshots/19_ingame_bala_qoi_disparada.png) | ![in-game AVIF coins](test/screenshots/20_ingame_moneda_avif_avance.png) |

Results of the v1.3.0 round: 19/21 files load and render (the 2 rejects are
intentional: a truncated AVIF and a malformed no-ispe AVIF that libavif
itself rejects), ICC profiles detected and converted where present (badge
`ICC→sRGB`), 10-bit AVIF → `RGB16`, 12-bit animated AVIF → `RGBA16`
playing in color, irot orientation applied, 16-bit JXL → `RGB16`, animated
JXL playing with real frame durations — and the platformer itself runs
normally with the extension loaded. The color conversion was verified
numerically (round-trip error ≤ 2/255 against the original photo; skcms vs
lcms ≤ 1/255). The v1.3.0b round converted the platformer's **own sprites**
to all four formats and played the game via MCP with real input (walk,
jump, shoot, freeze/step); the runtime terminal output and the editor log
were scanned for errors — zero addon-related lines. How to reproduce everything:
[`test/README.md`](test/README.md) · full report (Spanish):
[`test/TEST_REPORT_es.md`](test/TEST_REPORT_es.md).

## GitHub Actions

Push to `main` builds all three platforms. Tag `v*` (e.g. `v1.0.0`) to
create a Release with the packaged addon attached.

## Bundled third-party libraries

All decoders are vendored under `thirdparty/` and statically linked, so the
produced binary has minimal external runtime dependencies. Versions shipped
in v1.0.0:

| Library   | Version | License       |
|-----------|---------|---------------|
| godot-cpp | master  | MIT           |
| libavif   | 1.4.2   | BSD-2-Clause  |
| dav1d     | 1.4.3   | BSD-2-Clause  |
| libjxl    | 0.13.0  | BSD-3-Clause  |
| highway   | 1.2.0   | Apache-2.0    |
| brotli    | 1.1.0   | MIT           |
| skcms     | master  | BSD-3-Clause  |
| libheif   | 1.23.7  | LGPL-3.0-only |
| libde265  | 1.1.2   | LGPL-3.0-only |
| qoi       | 2021    | MIT           |

See [LICENSE](LICENSE) for the full attribution table and the LGPL notice
for `libheif` and `libde265`. Source for each library is shipped in the
repository so the binary can be rebuilt and relinked, as required by the
LGPL.

## Decode limits (v1.1.0)

Three Project Settings guard against crafted or oversized files. The caps
are read once and cached; set them to `0` to disable.

| Setting | Default | Meaning |
|---|---|---|
| `extended_images/max_pixels` | `268435456` (268 MP) | Maximum `width * height` accepted, checked **before** the decoder allocates its output buffer |
| `extended_images/max_file_size` | `268435456` (256 MiB) | Maximum input file size handed to a decoder |
| `extended_images/hdr_output` | `true` | Keep AVIF/JXL sources > 8 bits as 16-bit Godot Images (`RGBH`/`RGBAH` for float, `RGB16`/`RGBA16` for integer); `false` restores the v1.1 always-8-bit behavior |
| `extended_images/icc_conversion` | `true` | Convert colors from the file's ICC/CICP description to sRGB (v1.3.0); `false` restores the v1.2 raw-pixel behavior |

When a file exceeds a limit, the load fails and the console shows a message
naming the actual dimensions/size, the active limit and the setting to
raise. Files larger than 50 MP are unusual for game assets; if you load
them intentionally, raise `max_pixels` accordingly.

## Animations and HDR (v1.2.0)

`load("res://x.avif")` and the editor import pipeline still return the
first frame as an `ImageTexture`. To work with the full content, use the
new `ExtendedImageInfo` class:

```gdscript
var info := ExtendedImageInfo.new()
if info.load_file("res://spell.avif"):
    print("frames: ", info.get_frame_count())
    print("animated: ", info.is_animated())          # true for sequences
    print("bit depth: ", info.get_bit_depth())       # e.g. 10
    print("hdr: ", info.is_hdr())                   # float16 source
    for i in info.get_frame_count():
        var frame : Image = info.get_frame(i)       # orientation applied
        var dur := info.get_frame_duration(i)       # seconds
        # build your AnimatedTexture / SpriteFrames from here
```

`get_loop_count()` returns 0 for infinite loops; `get_total_duration()`
is the length in seconds of one full playback. AVIF timing comes from
the container's timescale; JXL timing from the animation header's ticks
per second.

Orientation (EXIF 1-8) stored in AVIF `irot`/`imir`, the JXL
`orientation` field or the HEIC `irot`/`imir` properties is applied
automatically to every frame — portrait photos from a phone now come out
upright.

## Encoding (v2.0.0)

Godot's `ImageFormatSaver` cannot be extended from a GDExtension, so
encoding is exposed through the `ExtendedImageFormat` class:

```gdscript
var img: Image = texture.get_image()

# JPEG XL — lossless by default (quality=100), byte-exact round-trip
var bytes := ExtendedImageFormat.encode_jxl_to_buffer(img)
ExtendedImageFormat.save_jxl(img, "user://photo.jxl")           # to disk
# lossy, visually lossless: quality 90 (d=1.0); effort 1..9 (default 5)
var smaller := ExtendedImageFormat.encode_jxl_to_buffer(img, 90, 7)

# AVIF (v2.1) — quality 90 lossy, speed 6; quality 100 = pixel-exact lossless
var avif := ExtendedImageFormat.encode_avif_to_buffer(img, 90, 6)
ExtendedImageFormat.save_avif(img, "user://photo.avif", 100, 6)

# QOI — 8-bit RGB/RGBA only, always lossless
ExtendedImageFormat.save_qoi(img, "user://sprite.qoi")

# Animated files (v2.1) — durations in ms per frame; loops: 0 = infinite,
# N = play N+1 times (same number ExtendedImageInfo.loop_count reads back)
var frames: Array[Image] = [frame0, frame1, frame2]
var durs := PackedFloat64Array([100.0, 150.0, 250.0])
ExtendedImageFormat.save_animated_avif(frames, "user://anim.avif", durs, 0, 90, 6)
ExtendedImageFormat.save_animated_jxl(frames, "user://anim.jxl", durs, 0, 100, 5)

# Embed an ICC profile on encode (JXL and AVIF; reads back via
# ExtendedImageInfo.get_icc_profile() byte-identical)
var icc := FileAccess.get_file_as_bytes("res://assets/profiles/display_p3.icc")
ExtendedImageFormat.save_jxl(img, "user://photo.jxl", 100, 5, icc)

# animated sources -> AnimatedTexture in one call
var info := ExtendedImageInfo.new()
info.load_file("res://assets/images/jxl_animated_traffic.jxl")
var anim: AnimatedTexture = info.get_animated_texture()
```

Supported inputs: `RGB8/RGBA8`, `RGB16/RGBA16`, `RGBH/RGBAH` (JXL, the
float-HDR paths encode lossless), `RGB8/RGBA8` (QOI). Other formats are
refused with a printed error — convert first (`img.convert(Image.FORMAT_RGBA8, false)`).

## Color management (v1.3.0)

Photos usually carry a color description — an embedded **ICC profile**
(AVIF/JXL/HEIC) or a **CICP/nclx** code (AVIF/HEIC) naming primaries and
transfer function. Without conversion, a Display-P3 photo looks
oversaturated and a gamma-2.2 photo looks washed out. The extension now
converts pixels to sRGB with skcms (bundled inside libjxl — no new
dependency):

```gdscript
var info := ExtendedImageInfo.new()
if info.load_file("res://photo.avif"):
    print("icc bytes: ", info.get_icc_profile().size())  # 0 = no profile
    # frames are already converted to sRGB (icc_conversion = true)
    var img : Image = info.get_frame(0)
```

Covered: matrix + parametric ICC profiles (sRGB, Display P3, BT.2020,
gamma 2.2/2.8, linear — what phones and the web produce) and CICP/nclx
code points for primaries (1/4/5/6/7/9/12/22) and transfers
(1/4/5/6/7/8/13/15). LUT-based profiles and PQ/HLG HDR sources are left
untouched (converting HDR without tone mapping would clip highlights).
Set `extended_images/icc_conversion` to `false` to get raw pixels.

Verified numerically in [test/](test/): a real photo re-expressed in
Display-P3 and BT.2020 with the profile embedded decodes back to the
original sRGB pixels with max error 1–2/255, and skcms agrees with lcms
(PIL) to 0–1/255 on the real test files.

## Known limitations

Remaining items are documented in
[docs/PLAN_LIMITACIONES_v2.md](docs/PLAN_LIMITACIONES_v2.md) and slated
for the next release:

- **HDR (PQ/HLG) is not tone-mapped.** v1.3 keeps HDR pixels in their
  source encoding; a display-referred sRGB output needs a tone mapping
  step (candidate for v2). LUT-based ICC profiles are also left
  unconverted for safety.
- **HEIC stays 8-bit.** The libheif pipeline outputs 8-bit interleaved
  RGB; 10/12-bit HEIC sources are quantized. AVIF/JXL do keep 16-bit.
- **No encoder.** The extension is decode-only.

Solved in v1.3.0: ICC→sRGB conversion for AVIF/JXL/HEIC plus
`get_icc_profile()`. Solved in v1.2.0: 16-bit/HDR output for AVIF and JXL,
EXIF orientation for all three container formats, animations exposed
through `ExtendedImageInfo`. Solved in v1.1.0: memory caps before decoding
and real library error messages.

If you only ship assets you control, none of these is blocking. If you
load user-supplied images (mods, uploads, etc.), see the security notes
below.

## Security

The extension processes untrusted byte streams (image files) and statically
links libraries with a non-trivial CVE history. Keep the extension updated;
each release pulls in the latest upstream security fixes. See
[SECURITY.md](SECURITY.md) for the reporting policy and hardening guidance.

## License

Project code is MIT licensed. See [LICENSE](LICENSE) for the full text and
the third-party attribution table (LGPL-3.0 notice for libheif/libde265).
