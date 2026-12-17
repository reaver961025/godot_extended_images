## [2.2.0] - 2026-12-17

### Changed — minimal export surface (hygiene, no behavior change)
- **Windows DLL: 295 dynamic exports → exactly 1** (`extended_images_library_init`).
  Root cause found and verified: libheif defines `LIBHEIF_EXPORTS` PUBLIC even
  for its static build, so under MinGW every public header expanded to
  `__declspec(dllexport)` and libheif's objects carried 294 `-export:heif_*`
  drectve directives. Those are explicit PE exports — no module .def nor
  `--exclude-all-symbols` can remove them afterwards (both approaches were
  tried and measured ineffective) — and they also force-pull every member of
  the archive into the DLL. Fix: define `LIBHEIF_STATIC_BUILD`, the
  upstream-sanctioned knob in `heif_export.h` that skips the whole
  dllexport/dllimport branch, via a directory-scoped `add_compile_definitions`
  right before `add_subdirectory(thirdparty/libheif)`. A new
  `src/module.def` listing only the entry point additionally disables
  MinGW's auto-export for everything else. Import baseline unchanged
  (KERNEL32 + UCRT only).
- **Linux .so: the dynamic table now exports exactly the GDExtension entry
  point.** A linker version script (`src/exports.map`) hides every packed
  thirdparty symbol — the v2.1.0 release .so had 318 thirdparty entries in
  `.dynsym` (heif_*/Brotli*/Jxl*/aom_*, 329 with `nm -D --defined-only`);
  now 0, with 1 GLOBAL defined symbol. Release .so is also ~1.5 MB smaller
  (15.9 → 14.4 MB). `-Bsymbolic`, `--gc-sections` and the glibc 2.29 floor
  machinery are unchanged; `scripts/check-linux-compat.sh` green on both
  configs.
- Both release and debug builds get the treatment (CI builds both). The
  round-trip suites were re-run against the new binaries: 16/16 and 21/21.

## [2.1.0] - 2026-12-16

### Added — all the encoders
- **AVIF encoding** via the vendored **libaom 3.15.3** (BSD-3; added to
  thirdparty/ as C-only build — no nasm/yasm needed anywhere; decode stays
  on dav1d):
  `ExtendedImageFormat.encode_avif_to_buffer(image, quality := 90, speed := 6, icc)`
  and `save_avif`. quality 100 = pixel-exact lossless: YUV 4:4:4 with the
  IDENTITY matrix (the AV1 planes ARE the RGB samples, full range), so an
  encode→decode round-trip preserves bytes and alpha exactly. Below 100 the
  quality maps to libavif's 0..100 scale; speed 0..10 (10 fastest).
- **Animated AVIF encoding**:
  `encode_animated_avif_to_buffer(frames, durations_ms, loops, quality, speed, icc)`
  — timescale 1000 (durations are milliseconds), loops: 0 = infinite,
  N = play N+1 times (matches `ExtendedImageInfo.loop_count` on decode).
- **Animated JPEG XL encoding**:
  `encode_animated_jxl_to_buffer(frames, durations_ms, loops, quality, effort, icc)`
  — lossless multi-frame (byte-exact per frame incl. float HDR), per-frame
  durations in ms, JXL num_loops semantics.
- **ICC passthrough on encode** for JXL and AVIF (optional `icc` argument,
  PackedByteArray): the profile is embedded verbatim
  (`JxlEncoderSetICCProfile` / AVIF icc box) and reads back byte-identical
  via `ExtendedImageInfo.get_icc_profile()`.
- New file helpers: `save_animated_jxl`, `save_animated_avif`. The
  `ExtendedImageFormat` API grows from 4 to 10 methods.

### Changed
- Linux release .so: 11.1 MB → 16.0 MB (+44%) with libaom linked in
  (C-only build; gc-sections keeps the aom decoder out — encode paths
  only). glibc floor verified UNCHANGED at 2.29 despite libaom: the retag
  table gained pthread_attr_getstacksize@2.2.5 and glibc_compat.c gained a
  pthread_setname_np shim (prctl) plus an LFS-safe fstat/fstat64 pair —
  aom's build cache-forces -D_FILE_OFFSET_BITS=64 project-wide.
- Windows release DLL grows accordingly (CI builds it from the same source).

### Verified
- v2.1.0 round-trip suite: AVIF lossy sanity, AVIF lossless RGB8/RGBA8
  byte-exact, AVIF animated (frames + durations + loops readback), AVIF and
  JXL ICC byte-identical, JXL animated lossless (data + durations + loops),
  save helpers.
- v2.0.0 suite: 16/16 unchanged.
- `check-linux-compat`: no UND GLIBC > 2.31; max required GLIBC_2.29.

## [2.0.0] - 2026-12-15

### Added — the add-on learns to WRITE
- **JPEG XL encoder** (`ExtendedImageFormat`):
  `encode_jxl_to_buffer(image, quality := 100, effort := 5)` and
  `save_jxl(image, path, quality, effort)`. quality 100 = bit-exact
  lossless (d=0, uses_original_profile); below that, perceptual distance
  d = (100-q)/10 (q=90 -> d=1.0, "visually lossless"). Accepts every
  layout the decoder produces: RGB8/RGBA8, RGB16/RGBA16 and RGBH/RGBAH
  (float HDR — always encoded lossless). Godot exposes no
  ImageFormatSaverExtension to GDExtensions, so saving lives on this
  dedicated class.
- **QOI encoder**: `encode_qoi_to_buffer(image)` / `save_qoi(image, path)`
  (RGB8/RGBA8, byte-exact round-trip).
- **`ExtendedImageInfo.get_animated_texture()`**: builds a ready-to-use
  `AnimatedTexture` from decoded AVIF/JXL animations — per-frame
  durations applied, loop count set.
- glibc symver entries for the encoder's double-precision math (hypot,
  fmod) — the Linux release .so keeps its glibc 2.29 floor.

### Changed — decoders honor the source's alpha
- JXL and QOI: opaque sources now decode as **RGB8** instead of always
  RGBA8 (25% less VRAM for opaque art, and format-exact round-trips with
  the new encoders). Sources WITH alpha still decode as RGBA8 as before.
- Linux release .so: 7.6 MB -> ~11.1 MB with the encoder linked in
  (~+46%; JXL encode at effort 5 included). gc-sections keeps the
  decoder-only paths as tight as before.

### Verified
- Round-trip suite 16/16: JXL lossless byte-exact on all six formats,
  QOI byte-exact, lossy q=90 sanity on smooth gradients, file helpers,
  AnimatedTexture build (frames + durations verified on a real animated
  JXL).
- Color-management regression: 14/14 unchanged (P3/BT.2020 vs lcms,
  HDR untouched, nclx identity).
- `check-linux-compat`: no UND GLIBC > 2.31; max required GLIBC_2.29.

## [1.4.0] - 2026-12-15

### Added
- **Optional HDR tone mapping** (`extended_images/hdr_tone_map`, default
  `false`). PQ/HLG sources (AVIF 10/12-bit, JXL HDR) can now be mapped to
  8-bit display-referred sRGB with a perceptual curve (PQ inverse OETF →
  luminance normalized to a 100-nit SDR white → Reinhard shoulder → sRGB
  encode) instead of being passed through with their coded transfer. The
  v1.3 default behavior (16-bit pass-through, no conversion) is unchanged.
  JXL HDR detection now also consults the structured color encoding
  (`JxlDecoderGetColorAsEncodedProfile`), since pre-ICCv4.4 profiles —
  including the identity-TRC profiles libjxl synthesizes for PQ/HLG —
  cannot semantically signal HDR. Numerically verified against the
  reference math on the PQ gradient: worst deviation 0.4/255 (criterion
  ≤ 3/255), monotonic, no hard clipping.
- **Linux binary size reduction** — thirdparty objects are now built with
  function-level sections and the final link garbage-collects unreachable
  code (`-ffunction-sections -fdata-sections` + `-Wl,--gc-sections`):
  release .so 8.9 MB → 7.6 MB (−15 %) with byte-identical decode output
  (14/14 PNG regression identical) and the glibc-2.31 compatibility gate
  unchanged (max required GLIBC_2.29).

### Changed
- The AVIF orientation logic (irot/imir) was factored into a helper shared
  by the regular and tone-mapped paths.

## [1.3.1] - 2026-12-13

### Fixed
- **Universal Linux build (glibc 2.31+, Debian 11 / Ubuntu 20.04)**: the
  v1.3.0 release .so failed to load on glibc 2.31 with
  `version GLIBC_2.34 not found` (refs dragged in by the CI-built
  libstdc++.a/libgcc_eh.a/dav1d: pthread_*@2.34, __libc_single_threaded@2.32,
  arc4random@2.36, __isoc23_strtol@2.38, fstat@2.33, _dl_find_object@2.35).
  Three-part fix: weak shims for the symbols 2.31 lacks
  (`src/glibc_compat.c`), forced historical symbol versions at compile
  time (`src/glibc_symver.h` via `-include`) and post-link version retag
  (`scripts/retag_glibc.py`, wired into `scripts/build-linux.sh`);
  `-Wl,-Bsymbolic` keeps the packed brotli/jxl/hwy symbols
  non-interposable. Windows DLL import baseline unchanged (UCRT).
- Full diagnosis and verification notes: `docs/P5_GLIBC_COMPAT.md`
  (dlopen RTLD_GLOBAL OK, entry point exported, zero UND GLIBC > 2.31,
  gate `scripts/check-linux-compat.sh`; the glibc floor is now **2.29**).
  Shipped originally as the v1.3.1-compat zip; tagged retroactively on
  2026-12-17.

## [1.3.0] - 2026-11-29

### Added
- **ICC → sRGB color conversion** for AVIF, JPEG XL and HEIC, powered by
  skcms (the CMS that ships inside libjxl — no new dependency). Files
  carrying a color profile now render with correct colors instead of
  looking washed-out or too saturated. Covered: matrix + parametric ICC
  profiles (what phones and the web produce: sRGB, Display P3, BT.2020,
  gamma 2.2/2.8, linear) and CICP/nclx descriptions (H.273 code points
  1/4/5/6/7/8/9/12/13/15/22 for primaries and transfer). Profiles are
  parsed per file; the transform runs in place on the decoded pixels
  before they are packed into the Godot `Image`, on both 8-bit and 16-bit
  output paths.
- **`ExtendedImageInfo.get_icc_profile()` / `has_icc_profile()`** — the
  file's original ICC bytes (AVIF `colr` box, JXL embedded profile, HEIC
  `rICC`/`prof` box), so tools can read or re-embed them.
- **`extended_images/icc_conversion`** ProjectSetting (default `true`)
  to turn the conversion off and get v1.2 raw-pixel behavior.
- Gallery test scene now shows an `ICC→sRGB` badge on converted files and
  reports `icc`/`icc_size` in `gallery_report.json`.

### Fixed
- **Build without nasm**: libavif's `LocalDav1d.cmake` hard-coded
  `-Denable_asm=true` for dav1d, so hosts without nasm failed to configure
  the vendored dav1d. It now honors `AVIF_DAV1D_ENABLE_ASM` (set to `false`
  by `AVIF_DAV1D_DISABLE_ASM=ON`; `scripts/build-linux.sh` had its no-nasm
  logic inverted — both fixed).

### Not converted (by design)
- PQ/HLG (HDR) sources and profiles whose transfer function is a lookup
  table (e.g. libjxl's synthesized kTRC LUT for PQ) are left untouched:
  squeezing PQ into sRGB without tone mapping would clip the whole
  highlight range. Tone mapping is the candidate for v2.

### Verified
- Numeric round-trip: the real `paris_icc_exif_xmp.png` photo re-expressed
  in Display-P3 and BT.2020 encodings with the crafted ICC embedded — the
  addon recovers the original sRGB pixels with max error 1–2/255.
- Engine agreement: converting with skcms vs lcms (PIL) using the exact
  ICC bytes the addon extracts: max difference 0–1/255 on real files.
- HDR files (10-bit PQ AVIF, PQ gradient JXL) byte-identical to the
  conversion-off run; HEIC nclx BT.709 files identical (709 chromaticities
  are sRGB).
- Full editor test against the official 2D Platformer demo: 18/18 MCP
  steps, 19/21 gallery files load (2 intentional rejects unchanged).

## [1.2.1] - 2026-11-26

### Fixed
- **The extension did not load in a real Godot editor** (found while testing
  inside the official 2D Platformer demo with Godot 4.7.2): the shared
  library failed with `undefined symbol: BrotliDefaultAllocFunc`. GNU ld
  processes archives left-to-right, and `libbrotlicommon` was listed before
  `libbrotlidec`/`libbrotlienc` in the link line, so the linker discarded it
  before dec/enc pulled in its symbols. The symbol-smoke-tests never caught
  this because it only manifests at `dlopen` time. Reordered the link line;
  verified loading and importing in Godot 4.7.2 stable.

## [1.2.0] - 2026-11-25

### Added
- **16-bit / HDR output.** AVIF and JXL sources with more than 8 bits per
  channel now decode to Godot's 16-bit `Image` formats instead of being
  quantized to 8 bits: float sources become `FORMAT_RGBH`/`FORMAT_RGBAH`
  (IEEE 754 half float, true HDR), integer 10/12/16-bit sources become
  `FORMAT_RGB16`/`FORMAT_RGBA16`. Controlled by the new
  `extended_images/hdr_output` ProjectSetting (default `true`; set `false`
  for the previous always-8-bit behavior). HEIC/QOI stay 8-bit (their
  pipelines output 8-bit interleaved RGB anyway).
- **Orientation applied.** Portrait photos no longer come out sideways:
  AVIF `irot`/`imir` boxes, the JXL `orientation` field (EXIF values 1-8)
  and the HEIC `irot`/`imir` item properties are applied to the decoded
  image before it is returned. Still images AND every animation frame.
- **Animations exposed: new `ExtendedImageInfo` class.** `load_file()` /
  `load_bytes()` decode every frame of an AVIF sequence or JXL animation
  (HEIC/QOI load their single still image), then expose
  `is_animated()`, `get_frame_count()`, `get_frame(i)`,
  `get_frame_duration(i)` (seconds, from the container timing),
  `get_frame_durations()`, `get_loop_count()` (0 = infinite),
  `get_total_duration()`, `get_bit_depth()`, `is_hdr()`,
  `get_has_alpha()` and `get_error()`. Plain `load("res://x.avif")`
  keeps returning the first frame as before.

### Fixed
- `ClockDirection` used by the new rotation code is a global godot enum
  (`ClockDirection::CLOCKWISE`), not `Image::CLOCKWISE` as first written.

## [1.1.0] - 2026-11-22

### Added
- **Pixel-count cap enforced before decoding.** `extended_images/max_pixels`
  (ProjectSettings, default 268 MP — same as Godot's WebP cap) is checked
  against the dimensions declared in the file header *before* the decoder
  allocates the output buffer, for all four formats (AVIF, JXL, HEIC, QOI).
  HEIC now also checks the handle dimensions before `heif_decode_image`,
  and JXL before the out-buffer event. Files exceeding the cap are rejected
  with a descriptive error instead of exhausting memory.
- **File-size cap enforced before decoding.**
  `extended_images/max_file_size` (default 256 MiB) rejects oversized
  inputs before they are handed to the decoders. Both caps are set to `0`
  to disable.
- **Real error messages.** Failed decodes now print the underlying library
  message: `avifResultToString()` for AVIF, a readable name for the
  `JxlDecoderStatus` (including "truncated file" vs "corrupt") for JXL,
  and `heif_error.message` for HEIC. QOI reports corrupt/truncated input.
  Errors that used to be silent `nullptr` returns (e.g. basic-info
  failures) are also reported.
- CI now builds **both** `template_debug` and `template_release` for Linux
  and Windows, and the release job attaches the four binaries plus the
  packaged addon zip.

### Security
- Mitigates memory-exhaustion vectors through crafted headers (huge
  declared dimensions) and oversized files, complementing the upstream
  library updates from v1.0.0.

## [1.0.0] - 2026-11-22

### Added
- Initial public release of `godot_extended_images`.
- GDExtension for Godot Engine 4.3–4.7 adding support for AVIF, JPEG XL,
  HEIC/HEIF and QOI image formats.
- `ImageFormatLoader` and `ResourceFormatLoader` registration so `load()` and
  the editor import pipeline pick up the new extensions automatically.
- `EditorPreviewGeneratorExtended` so the FileSystem dock shows thumbnails.
- CMake build with vendored third-party libraries (static linking).
- Build scripts for Linux, Windows (LLVM-MinGW cross-compile) and macOS
  (universal x86_64 + arm64 binary).
- GitHub Actions workflow `build.yml` that compiles all three platforms and
  publishes a release on tags `v*`.
- MIT License for the project's own code, plus a `LICENSE` file with the
  full third-party attribution table required by the LGPL dependencies.
- `SECURITY.md` with a vulnerability reporting policy.

### Security
- Updated `libavif` to **1.4.2** (was 1.1.1 in the original source dump).
  The 1.1.1 → 1.4.x line fixes multiple memory-safety issues, including the
  integer overflows in `avifImageRGBToYUV` and the memory errors reported by
  Fudan University / oss-fuzz.
- Updated `libjxl` to **0.13.0** (was 0.12.0). The 0.12.0 → 0.13.0 update
  contains multiple security fixes, including a severe-vulnerability fix in
  the bundled `brotli` (now 1.2.1) and additional hardening across the
  decoder, box buffers and plugins.
- Updated `libheif` to **1.23.7** (was 1.23.4). The 1.23.5 / 1.23.6 / 1.23.7
  releases fix more than 14 issues, several rated High, including
  out-of-bounds reads in the OpenH264 plugin, AV1 size-check bypass,
  use-after-free in parallel grid decoding, heap buffer overflows and
  multiple CPU-exhaustion / memory-exhaustion DoS vectors triggered by tiny
  crafted files (e.g. a 351-byte AVIF that allocated gigabytes of memory).
- Updated `brotli` to **1.1.0**, `highway` to **1.2.0** and refreshed
  `skcms` to its current mirror tip.
- `dav1d` kept at **1.4.3** (no security advisory against it); the
  duplicate copy at the repository root was removed — only the canonical
  copy under `thirdparty/libavif/ext/dav1d/` remains.

### Repository hygiene
- Removed the duplicated `dav1d/` directory at the repository root (the copy
  that the build actually uses lives under
  `thirdparty/libavif/ext/dav1d/`). The two copies were byte-for-byte
  identical (verified by SHA-256 of `src/decode.c`); the duplicate only
  added ~14 MB of weight and confusion.
- Removed the `.git` directory that was bundled inside `dav1d/`.
- Removed the empty `docs/` directory.

### Known limitations (to be addressed in a future release)
- All images are decoded to 8 bits per channel; HDR / >8-bit content in AVIF,
  JPEG XL and HEIC is reduced to 8-bit RGB/RGBA.
- EXIF orientation and ICC color profiles are ignored (AVIF explicitly
  ignores Exif and XMP; JXL and HEIC do not request metadata).
- Animated AVIF and animated JXL return only the first frame.
- No pixel-count or memory limit is enforced before decoding; very large
  valid images can exhaust memory. A configurable cap is planned.
- Errors return generic `ERR_PARSE_ERROR`; the underlying library message
  is not surfaced.

See `docs/PLAN_LIMITACIONES_v2.md` (and the accompanying analysis document)
for the detailed plan to address these.
